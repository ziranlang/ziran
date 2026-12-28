import { readFileSync } from "node:fs";
import { constants } from "node:os";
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

// time.clock uses separate seconds and nanoseconds. Keep absolute deadlines
// in the same monotonic domain as hrtime, even across repeated waits.
function clock(op: unknown, id: unknown, seconds: unknown, nanos: unknown) {
  if (id !== 1) {
    return [ENOSYS];
  }
  if (op === 0) {
    return [0, ...process.hrtime()];
  }
  if (op !== 6 && op !== 7) {
    return [ENOSYS];
  }
  if (
    typeof seconds !== "number" ||
    !Number.isInteger(seconds) ||
    seconds < 0 ||
    seconds >= 2 ** 63 ||
    typeof nanos !== "number" ||
    !Number.isInteger(nanos) ||
    nanos < 0 ||
    nanos >= 1e9
  ) {
    return [EINVAL];
  }
  const deadline =
    BigInt(seconds) * 1000000000n +
    BigInt(nanos) +
    (op === 6 ? process.hrtime.bigint() : 0n);
  const lock = new Int32Array(new SharedArrayBuffer(4));
  for (;;) {
    const remaining = deadline - process.hrtime.bigint();
    if (remaining <= 0n) {
      return [0, 0, 0];
    }
    Atomics.wait(lock, 0, 0, Math.min(Number(remaining) / 1e6, 2147483647));
  }
}

export function nodeNative(name: string) {
  if (process.platform === "linux") {
    if (name === "host.identity") {
      return identity;
    }
    if (name === "time.clock") {
      return clock;
    }
  }
  throw new CompatibilityModuleUnavailable(name);
}
