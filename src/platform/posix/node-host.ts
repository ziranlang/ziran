import { nodeChildRequest, nodeFileRequest } from "./node-files.ts";
import { closeSync, openSync, readdirSync, readFileSync, readSync } from "node:fs";
import {
  hostname,
  constants,
  endianness,
  getPriority,
  machine as kernelMachine
} from "node:os";
import { CompatibilityModuleUnavailable } from "../web/execution.ts";

const { EINVAL, EIO, ENOENT, ENOSYS, ESRCH } = constants.errno;

// The Linux host.identity interface returns errno followed by the requested
// fields. Read the calling thread, including saved IDs and the kernel's exact
// supplementary group list (Node's getgroups can append the effective GID).
function identity(kind: unknown, pid: unknown) {
  try {
    if (kind === 3 || kind === 4) {
      if (
        typeof pid !== "number" ||
        !Number.isInteger(pid) ||
        pid < -2147483648 ||
        pid > 2147483647
      ) {
        return [EINVAL];
      }
      if (pid < 0) {
        return [ESRCH];
      }
      const stat = readFileSync(`/proc/${pid || "thread-self"}/stat`, "utf8");
      // comm is parenthesized and may itself contain spaces and parentheses.
      const fields = stat.slice(stat.lastIndexOf(")") + 2).split(" ");
      const id = Number(fields[kind === 3 ? 2 : 3]);
      return Number.isInteger(id) ? [0, id] : [EIO];
    }
    const status = readFileSync("/proc/thread-self/status", "utf8");
    function values(key: string) {
      const row = status.split("\n").find((line) => line.startsWith(key + ":"));
      if (row === undefined) {
        throw Error("Missing process status field");
      }
      const text = row.slice(key.length + 1).trim();
      return text ? text.split(/\s+/).map(Number) : [];
    }
    if (kind === 0) {
      return [0, process.pid, process.ppid, values("Pid")[0]];
    }
    if (kind === 1 || kind === 2) {
      return [0, ...values(kind === 1 ? "Uid" : "Gid").slice(0, 3)];
    }
    if (kind === 5) {
      return [0, ...values("Groups")];
    }
    return [EINVAL];
  } catch (error) {
    const code = Math.abs((error as NodeJS.ErrnoException).errno ?? EIO);
    return [code === ENOENT && (kind === 3 || kind === 4) ? ESRCH : code];
  }
}

// Linux exposes the full CPU bitmap in high-to-low 32-bit groups, even
// for threads restricted to a single CPU. The syscall copies whole kernel
// words and leaves all bytes beyond that prefix alone.
function scheduler(kind: unknown, pid: unknown, size: unknown) {
  if (
    typeof pid !== "number" ||
    !Number.isInteger(pid) ||
    pid < -2147483648 ||
    pid > 2147483647
  ) {
    return [EINVAL];
  }
  try {
    if (kind === 3 || kind === 11) {
      if (kind === 11 && pid !== 0) {
        return [EINVAL];
      }
      const stat = readFileSync("/proc/thread-self/stat", "utf8");
      const cpu = Number(stat.slice(stat.lastIndexOf(")") + 2).split(" ")[36]);
      if (!Number.isInteger(cpu) || cpu < 0) {
        return [EIO];
      }
      if (kind === 3) {
        return [0, cpu];
      }
      // Use the sampled CPU’s topology even if this thread has migrated.
      const node = readdirSync(`/sys/devices/system/cpu/cpu${cpu}`).find((name) =>
        /^node[0-9]+$/.test(name)
      );
      return node ? [0, cpu, Number(node.slice(4))] : [ENOSYS];
    }
    if (kind !== 4) {
      return [ENOSYS];
    }
    const word = /64|s390x/.test(kernelMachine()) ? 8 : 4;
    if (
      typeof size !== "number" ||
      size <= 0 ||
      size > 2147483647 ||
      size % word !== 0
    ) {
      return [EINVAL];
    }
    if (pid < 0) {
      return [ESRCH];
    }
    const status = readFileSync(`/proc/${pid || "thread-self"}/status`, "utf8");
    const text = /^Cpus_allowed:\s+([\da-f,]+)$/m.exec(status)?.[1].replaceAll(",", "");
    if (!text) {
      return [EIO];
    }
    const length = Math.ceil(text.length / (word * 2)) * word;
    if (size < length) {
      return [EINVAL];
    }
    const bytes = Buffer.from(text.padStart(length * 2, "0"), "hex").reverse();
    if (endianness() === "BE") {
      if (word === 8) {
        bytes.swap64();
      } else {
        bytes.swap32();
      }
    }
    return [0, bytes.toString("latin1")];
  } catch (error) {
    const code = Math.abs((error as NodeJS.ErrnoException).errno ?? EIO);
    return [code === ENOENT ? ESRCH : code];
  }
}

// getpriority for a group or user returns the lowest nice value among
// matching threads. Thread names may contain spaces, newlines and ')'.
function taskStat(path: string) {
  const stat = readFileSync(path + "/stat", "utf8");
  const fields = stat.slice(stat.lastIndexOf(")") + 2).split(" ");
  const group = Number(fields[2]);
  const nice = Number(fields[16]);
  if (!Number.isInteger(group) || !Number.isInteger(nice)) {
    throw Error("Invalid Linux task statistics");
  }
  return { group, nice };
}

function resources(kind: unknown, which: unknown, who: unknown) {
  if (kind !== 1) {
    return [ENOSYS];
  }
  if (
    (which !== 0 && which !== 1 && which !== 2) ||
    typeof who !== "number" ||
    !Number.isInteger(who) ||
    who < 0 ||
    who > 0xffffffff
  ) {
    return [EINVAL];
  }
  try {
    if (which === 0) {
      return who > 0x7fffffff ? [ESRCH] : [0, getPriority(who)];
    }
    const id =
      who || (which === 1 ? taskStat("/proc/thread-self").group : process.getuid!());
    let best = Infinity;
    for (const pid of readdirSync("/proc")) {
      if (!/^\d+$/.test(pid)) {
        continue;
      }
      const base = `/proc/${pid}`;
      try {
        if (which === 1 && taskStat(base).group !== id) {
          continue;
        }
        for (const tid of readdirSync(base + "/task")) {
          const path = `${base}/task/${tid}`;
          try {
            if (which === 2) {
              const uid = /^Uid:\s+(\d+)/m.exec(readFileSync(path + "/status", "utf8"));
              if (!uid) {
                return [EIO];
              }
              if (Number(uid[1]) !== id) {
                continue;
              }
            }
            const { group, nice } = taskStat(path);
            if (which === 2 || group === id) {
              best = Math.min(best, nice);
            }
          } catch (error) {
            // A thread can exit between enumeration and reading its files.
            if (!vanished(error)) {
              throw error;
            }
          }
        }
      } catch (error) {
        if (!vanished(error)) {
          throw error;
        }
      }
    }
    return Number.isFinite(best) ? [0, best] : [ESRCH];
  } catch (error) {
    return [Math.abs((error as NodeJS.ErrnoException).errno ?? EIO)];
  }
}

function vanished(error: unknown) {
  const code = (error as NodeJS.ErrnoException).code;
  return code === "ENOENT" || code === "ESRCH";
}

// Linux supplies AT_PAGESZ and AT_CLKTCK at startup. The auxiliary vector
// contains pairs of native words in the ELF class of this process.
const configuration = new Map<number, number>();

function machine(kind: unknown, key: unknown): number[] {
  if (kind === 4) {
    // Match the native memory volume's sysinfo sample, including buffers.
    const [error, page] = machine(2, 0);
    if (error) {
      return [error];
    }
    try {
      const info = readFileSync("/proc/meminfo", "utf8");
      function bytes(field: string) {
        const row = new RegExp(`^${field}:\\s+(\\d+) kB$`, "m").exec(info);
        if (!row) {
          throw Error("Missing Linux memory field");
        }
        return Number(row[1]) * 1024;
      }
      return [
        0,
        page,
        Math.floor(bytes("MemTotal") / page),
        Math.floor((bytes("MemFree") + bytes("Buffers")) / page)
      ];
    } catch (error) {
      return [Math.abs((error as NodeJS.ErrnoException).errno ?? EIO)];
    }
  }
  if (kind !== 2 || (key !== 0 && key !== 1)) {
    return [ENOSYS];
  }
  try {
    if (!configuration.has(key)) {
      const elfClass = Buffer.alloc(1);
      const fd = openSync("/proc/self/exe", "r");
      try {
        if (readSync(fd, elfClass, 0, 1, 4) !== 1 || ![1, 2].includes(elfClass[0])) {
          return [EIO];
        }
      } finally {
        closeSync(fd);
      }
      const bytes = Uint8Array.from(readFileSync("/proc/self/auxv"));
      const words =
        elfClass[0] === 2
          ? new BigUint64Array(bytes.buffer)
          : new Uint32Array(bytes.buffer);
      for (let i = 0; i + 1 < words.length && words[i]; i += 2) {
        const tag = Number(words[i]);
        const value = Number(words[i + 1]);
        if ((tag === 6 || tag === 17) && Number.isSafeInteger(value) && value > 0) {
          configuration.set(tag === 6 ? 0 : 1, value);
        }
      }
    }
    const value = configuration.get(key);
    return value === undefined ? [EIO] : [0, value];
  } catch (error) {
    return [Math.abs((error as NodeJS.ErrnoException).errno ?? EIO)];
  }
}

const nanosPerSecond = 1000000000n;

function timerClock(id: unknown) {
  switch (id) {
    case 0:
      return () => BigInt(Date.now()) * 1000000n;
    case 1:
      return process.hrtime.bigint;
    case 2:
    case 3:
      return () => {
        const { user, system } =
          id === 2 ? process.cpuUsage() : process.threadCpuUsage();
        return BigInt(user + system) * 1000n;
      };
    case 7:
      // Linux uptime includes suspended time, unlike CLOCK_MONOTONIC.
      return () => {
        const [seconds, fraction] = readFileSync("/proc/uptime", "utf8")
          .split(" ")[0]
          .split(".");
        return BigInt(seconds) * nanosPerSecond + BigInt(fraction.padEnd(9, "0"));
      };
  }
}

function timerDuration(seconds: unknown, nanos: unknown) {
  if (
    typeof seconds === "number" &&
    Number.isInteger(seconds) &&
    seconds >= 0 &&
    seconds < 2 ** 63 &&
    typeof nanos === "number" &&
    Number.isInteger(nanos) &&
    nanos >= 0 &&
    nanos < 1e9
  ) {
    return BigInt(seconds) * nanosPerSecond + BigInt(nanos);
  }
}

function timerFields(ns: bigint) {
  return [Number(ns / nanosPerSecond), Number(ns % nanosPerSecond)];
}

// SIGEV_NONE sends no notifications. Read elapsed time from the selected clock
// on each query, keeping periodic expirations aligned with the first deadline.
const clockTimers = new WeakMap<
  object,
  { now: () => bigint; deadline: bigint; interval: bigint }
>();

function clockTimer(
  op: unknown,
  key: unknown,
  flags?: unknown,
  seconds?: unknown,
  nanos?: unknown,
  intervalSeconds?: unknown,
  intervalNanos?: unknown
) {
  if (op === 0) {
    const now = timerClock(key);
    if (!now) {
      return [key === 4 || key === 5 || key === 6 ? constants.errno.ENOTSUP : EINVAL];
    }
    const handle = {};
    clockTimers.set(handle, { now, deadline: 0n, interval: 0n });
    return [0, handle];
  }
  if (!key || typeof key !== "object") {
    return [EINVAL];
  }
  const timer = clockTimers.get(key);
  if (!timer) {
    return [EINVAL];
  }
  if (op === 1) {
    clockTimers.delete(key);
    return [0];
  }
  if (op === 2) {
    return [0, 0];
  }
  if (op !== 3 && op !== 4) {
    return [EINVAL];
  }
  let now: bigint;
  try {
    now = timer.now();
  } catch (error) {
    return [Math.abs((error as NodeJS.ErrnoException).errno ?? EIO)];
  }
  let remaining = timer.deadline - now;
  if (remaining <= 0n) {
    remaining = timer.interval ? timer.interval - (-remaining % timer.interval) : 0n;
  }
  const reply = [0, ...timerFields(remaining), ...timerFields(timer.interval)];
  if (op === 4) {
    const value = timerDuration(seconds, nanos);
    const interval = timerDuration(intervalSeconds, intervalNanos);
    if (
      typeof flags !== "number" ||
      !Number.isInteger(flags) ||
      flags < -2147483648 ||
      flags > 2147483647 ||
      value === undefined ||
      interval === undefined
    ) {
      return [EINVAL];
    }
    timer.deadline = value !== 0n && !(flags & 1) ? now + value : value;
    timer.interval = value ? interval : 0n;
  }
  return reply;
}

// time.clock uses separate seconds and nanoseconds. Keep absolute deadlines
// in the same monotonic domain as hrtime, even across repeated waits.
function clock(op: unknown, id: unknown, seconds: unknown, nanos: unknown) {
  if (op === 0 && id === 0) {
    const ms = Date.now();
    return [0, Math.floor(ms / 1000), (ms % 1000) * 1000000];
  }
  if (id !== 1) {
    return [ENOSYS];
  }
  if (op === 0) {
    return [0, ...process.hrtime()];
  }
  if (op !== 6 && op !== 7) {
    return [ENOSYS];
  }
  const duration = timerDuration(seconds, nanos);
  if (duration === undefined) {
    return [EINVAL];
  }
  const deadline = duration + (op === 6 ? process.hrtime.bigint() : 0n);
  const lock = new Int32Array(new SharedArrayBuffer(4));
  for (;;) {
    const remaining = deadline - process.hrtime.bigint();
    if (remaining <= 0n) {
      return [0, 0, 0];
    }
    Atomics.wait(lock, 0, 0, Math.min(Number(remaining) / 1e6, 2147483647));
  }
}

// Match the process service snapshot used by native command-line images.
export function nodeValueService(name: string, request: unknown) {
  if (name === "process" && request === null) {
    return process.argv.slice();
  }
  if (
    name === "process" &&
    request !== null &&
    typeof request === "object" &&
    "child" in request
  ) {
    return nodeChildRequest(request);
  }
  if (
    name === "process" &&
    request !== null &&
    typeof request === "object" &&
    "file" in request
  ) {
    return nodeFileRequest(request);
  }
  if (
    name === "process" &&
    request !== null &&
    typeof request === "object" &&
    "fact" in request
  ) {
    switch (request.fact) {
      case "environment":
        return { ...process.env };
      case "cwd":
        return process.cwd();
      case "hostname":
        return hostname();
      case "execPath":
        return process.execPath;
      case "pid":
        return process.pid;
    }
  }
}

export function nodeNative(name: string) {
  if (process.platform === "linux") {
    if (name === "host.machine") {
      return machine;
    }
    if (name === "host.scheduler") {
      return scheduler;
    }
    if (name === "host.resources") {
      return resources;
    }
    if (name === "host.identity") {
      return identity;
    }
    if (name === "host.clockTimer") {
      return clockTimer;
    }
    if (name === "time.zoneFile") {
      return (key: string) => {
        if (
          !key ||
          key.length >= 1024 ||
          key.startsWith("/") ||
          key.includes("..") ||
          /[\\:\0]/.test(key)
        ) {
          return null;
        }
        try {
          const data = readFileSync(
            key === "Local" ? "/etc/localtime" : `/usr/share/zoneinfo/${key}`
          );
          return data.length >= 44 &&
            data.length < 65536 &&
            data.toString("ascii", 0, 4) === "TZif"
            ? data.toString("latin1")
            : null;
        } catch {
          return null;
        }
      };
    }
    if (name === "time.clock") {
      return clock;
    }
  }
  throw new CompatibilityModuleUnavailable(name);
}
