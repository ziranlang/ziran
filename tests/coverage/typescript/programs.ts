import fs from "node:fs";
import { installReader } from "../../../src/zx/reader.ts";
import { once } from "node:events";
import path from "node:path";
import { availableParallelism } from "node:os";
import { Worker, workerData, parentPort, isMainThread } from "node:worker_threads";
import { spawnSync } from "node:child_process";
import { decode } from "../../../src/zx/format.ts";
import { usesPage, webBindings } from "../../../src/platform/web/execution.ts";
import { webArguments } from "../freeze.ts";
import { nativeLinker } from "../native.ts";
import { serveWindow } from "../javascript/isolated-window.ts";
import type { Observation } from "./oracle.ts";
import { MARK, type Program, usesWebTransport } from "./probes.ts";

type Artifacts = {
  // A bundled copy of this module, for suites that start it long after the freeze.
  program?: string;
  prepareServices?: string;
  javascript?: { sources: string; include: string; browser: boolean };
  profile?: string;
  typescript?: string;
  root: string;
  directory: string;
  compiler: string;
  runner: string;
  worker: string;
  reader: string;
  engine: Parameters<typeof webArguments>[2];
};
type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

// Keep result order independent of completion order. Share only frozen inputs.
export async function runPrograms(
  artifacts: Artifacts,
  env: NodeJS.ProcessEnv,
  programs: Program[],
  expected: Record<string, Observation>
) {
  const language = artifacts.javascript ? "JavaScript" : "TypeScript";
  const prefix = artifacts.profile ?? "cases";
  const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
  if (!Number.isSafeInteger(jobs) || jobs < 1 || jobs > availableParallelism()) {
    throw Error("ZIRAN_COVERAGE_JOBS must be between 1 and the number of processors");
  }
  const count = Math.min(jobs, programs.length);
  const results: Result[] = new Array(programs.length);
  const workers: Worker[] = [];
  let done = 0;
  try {
    await Promise.all(
      Array.from(
        { length: count },
        (_, index) =>
          new Promise<void>((resolve, reject) => {
            const batch = programs
              .filter((_, i) => i % count === index)
              .map(
                ({
                  id,
                  feature,
                  tsx,
                  secureContext,
                  securePage,
                  deviceAccess,
                  marked
                }) => ({
                  id,
                  feature,
                  tsx,
                  secureContext,
                  securePage,
                  deviceAccess,
                  marked
                })
              );
            const task = new Worker(artifacts.program ?? new URL(import.meta.url), {
              // Native programs run in per-worker subdirectories. Dynamic scripts
              // must use the same captured compiler as the initial page image.
              env: { ...env, BUILD_DIR: path.dirname(artifacts.compiler) },
              workerData: {
                ...artifacts,
                output: path.join(artifacts.directory, `${prefix}-${index}`),
                programs: batch,
                expected: Object.fromEntries(batch.map(({ id }) => [id, expected[id]]))
              }
            });
            workers.push(task);
            let next = index;
            task.on("message", (result: Result) => {
              if (
                programs[next]?.id !== result.id ||
                programs[next].feature !== result.feature
              ) {
                reject(Error(`Unexpected ${language} worker result ${result.id}`));
                return;
              }
              results[next] = result;
              next += count;
              done++;
              if (
                result.status === "fail" ||
                done % 100 === 0 ||
                done === programs.length
              ) {
                process.stderr.write(
                  `${language} ${done}/${programs.length} ${result.id}: ${result.status} ${result.detail ?? ""}\n`
                );
              }
            });
            task.once("error", reject);
            task.once("exit", (code) => {
              if (code || next < programs.length) {
                reject(Error(`${language} worker ${index} exited early (${code})`));
              } else {
                resolve();
              }
            });
          })
      )
    );
    return results;
  } finally {
    await Promise.all(workers.map((task) => task.terminate()));
  }
}

if (!isMainThread) {
  void (workerData.keyboard ? serve() : work());
}

async function serve() {
  // Node tracks raw descriptors per worker. Keep the writer here from open
  // through EOF, including when a program exits before requesting a key.
  const port = parentPort!;
  let file = -1;
  function close() {
    const fd = file;
    file = -1;
    if (fd >= 0) {
      fs.closeSync(fd);
    }
  }
  const address = await serveWindow((line, last) => {
    if (file < 0) {
      return false;
    }
    try {
      fs.writeSync(file, line);
      return true;
    } finally {
      if (last) {
        close();
      }
    }
  }, workerData.deviceAccess);
  port.on("message", (input: string | null) => {
    try {
      close();
      if (input !== null) {
        file = fs.openSync(input, "r+");
      }
      port.postMessage(null);
    } catch (error) {
      port.postMessage(error);
    }
  });
  port.postMessage(address);
}

// The reader opens synchronously at startup. Wait for the writer before
// spawning it, and for cleanup before reusing this worker's FIFO.
export async function withKeyboard<T>(server: Worker, input: string, run: () => T) {
  async function setInput(path: string | null) {
    server.postMessage(path);
    const [error] = await once(server, "message");
    if (error) {
      throw error;
    }
  }
  server.ref();
  try {
    await setInput(input);
    try {
      return await run();
    } finally {
      await setInput(null);
    }
  } finally {
    server.unref();
  }
}

async function work() {
  const {
    root,
    directory,
    javascript,
    prepareServices,
    compiler,
    runner,
    worker,
    engine,
    programs,
    expected,
    output
  } = workerData;
  installReader(new Uint8Array(fs.readFileSync(workerData.reader)));
  fs.mkdirSync(output);
  // The HTML executable uses $ORIGIN to locate the measured provider.
  const providers = ["zx-html.so"];
  if (programs.some(usesWebTransport)) {
    providers.push("libzx-webtransport.so");
  }
  for (const provider of providers) {
    fs.symlinkSync(path.join(directory, provider), path.join(output, provider));
  }
  function requireCommand(
    executable: string,
    args: string[],
    env: NodeJS.ProcessEnv = process.env
  ) {
    const result = spawnSync(executable, args, {
      cwd: root,
      env,
      input: "",
      encoding: "utf8",
      timeout: 60000,
      maxBuffer: 4 * 1024 * 1024
    });
    if (result.error) {
      throw result.error;
    }
    if (result.signal) {
      throw Error(`${executable} terminated by ${result.signal}`);
    }
    if (result.status !== 0) {
      throw Error(
        `${executable} ${args.join(" ")}\n${result.stderr.slice(-3000)}${result.stdout.slice(-3000)}`
      );
    }
    return result.stdout;
  }
  const include = javascript ? javascript.include : path.join(directory, "include/src"),
    runtime = path.join(directory, "runtime.o");
  const standalone = nativeLinker(
    output,
    requireCommand,
    compiler,
    include,
    runtime,
    prepareServices
  );
  const html = nativeLinker(
    output,
    requireCommand,
    compiler,
    include,
    runtime,
    prepareServices,
    [],
    true
  );
  const native = (image: string) =>
    usesPage(webBindings(decode(fs.readFileSync(image))))
      ? html(image)
      : standalone(image);
  // Programs that need a trustworthy origin get the address of a page on a private
  // server, as they do in the browser. The server runs beside this thread, which waits
  // for each program.
  let server: Worker;
  const input = path.join(output, "input");
  let address = "";
  const origins = new Map<string, string>();
  async function host(
    file: string,
    secure: boolean,
    deviceAccess: Program["deviceAccess"],
    run: (env: object) => string
  ) {
    if (!secure) {
      return run({});
    }
    if (deviceAccess) {
      let url = origins.get(deviceAccess);
      if (!url) {
        const worker = new Worker(workerData.program ?? new URL(import.meta.url), {
          workerData: { keyboard: true, deviceAccess }
        });
        const [address] = await once(worker, "message");
        worker.unref();
        origins.set(deviceAccess, address);
        url = String(address);
      }
      const origin = new URL(url).origin;
      return run({
        ZIRAN_HTML_ADDRESS: url,
        ZIRAN_HTML_INPUT: "",
        ZIRAN_HTML_AUDIO_INPUT_ORIGIN:
          deviceAccess === "audio-capabilities" ? origin : "",
        ZIRAN_HTML_MIDI_ORIGIN: deviceAccess === "midi" ? origin : ""
      });
    }
    if (!address) {
      requireCommand("mkfifo", [input]);
      server = new Worker(workerData.program ?? new URL(import.meta.url), {
        workerData: { keyboard: true }
      });
      [address] = await once(server, "message");
      server.unref();
    }
    const usesInput = /\/probe\/(?:keydown|touch-)/.test(fs.readFileSync(file, "utf8"));
    const execute = () =>
      run({
        ZIRAN_HTML_ADDRESS: address,
        ZIRAN_HTML_MIDI_ORIGIN: "",
        ZIRAN_HTML_AUDIO_INPUT_ORIGIN: "",
        ZIRAN_HTML_INPUT: usesInput ? input : ""
      });
    return usesInput ? withKeyboard(server, input, execute) : execute();
  }
  const describe = (error: unknown) =>
    String(error)
      .replaceAll(directory + "/", "")
      .replaceAll(root + "/", "")
      .replace(/[ \t]+\n/g, "\n")
      .trim()
      .slice(0, 700);
  for (const {
    id,
    feature,
    tsx,
    secureContext,
    securePage,
    deviceAccess,
    marked
  } of programs) {
    const secure = secureContext || securePage;
    const source = javascript
      ? path.join(javascript.sources, id + ".js")
      : path.join(workerData.typescript ?? directory, id + (tsx ? ".tsx" : ".ts"));
    // Each worker finishes all three backends before starting the next image.
    // Reuse its private path instead of accumulating thousands of large images.
    const image = path.join(output, "case.zx");
    fs.rmSync(image, { force: true });
    try {
      requireCommand(compiler, ["source", source, "-o", image]);
    } catch (error) {
      parentPort!.postMessage({
        id,
        feature,
        status: "fail",
        backends: { compile: "fail" },
        detail: describe(error)
      });
      continue;
    }
    const backends: Record<string, string> = {};
    const failures: string[] = [];
    async function observe(name: string, run: () => string | Promise<string>) {
      try {
        const lines = await run();
        const output = marked
          ? lines
              .split("\n")
              .filter((line) => line.startsWith(MARK))
              .join("\n")
          : lines;
        const reference: Observation = expected[id];
        const wanted =
          typeof reference === "string"
            ? reference
            : name === "portable"
              ? reference.chromium
              : reference.node;
        if (output !== wanted) {
          throw Error(
            `expected ${JSON.stringify(wanted)}, observed ${JSON.stringify(output)}`
          );
        }
        backends[name] = "pass";
      } catch (error) {
        backends[name] = "fail";
        failures.push(`${name}: ${describe(error)}`);
      }
    }
    const direct = (executable: string, args: string[]) =>
      host(source, secure, deviceAccess, (extra) =>
        requireCommand(executable, args, { ...process.env, ...extra }).replace(
          /\n$/,
          ""
        )
      );
    await observe("zx", () => direct(runner, [image]));
    await observe("portable", () =>
      requireCommand(process.execPath, [
        ...webArguments(image, [worker], engine, true, secure),
        ...(secure ? ["--secure-window"] : [])
      ]).replace(/\n$/, "")
    );
    await observe("native", () => direct(native(image), []));
    parentPort!.postMessage({
      id,
      feature,
      status: failures.length ? "fail" : "pass",
      backends,
      ...(failures.length ? { detail: failures.join("; ") } : {})
    });
  }
}
