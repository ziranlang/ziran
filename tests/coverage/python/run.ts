import { createHash } from "node:crypto";
import fs from "node:fs";
import { availableParallelism } from "node:os";
import path from "node:path";
import { Worker } from "node:worker_threads";
import { freeze, freezeImageReader, freezeWebEngine } from "../freeze.ts";
import { commands, freezePageInputs, verifyPageInputs } from "./commands.ts";
import type { Result } from "./cases.ts";
import { verify } from "./verify.ts";

export async function python(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  only?: string[]
) {
  const directory = path.join(scratch, "python");
  fs.mkdirSync(directory, { recursive: true });
  const environment = { ...env };
  const run = commands(root, directory, environment);
  const version = run("python3", [
    "-I",
    "-c",
    "import sys; print(sys.implementation.name, sys.version)"
  ]);
  if (!version.startsWith("cpython 3.13.")) {
    throw Error(`Expected CPython 3.13, got ${version}`);
  }
  const fixtures = path.join(root, "tests/coverage/python/programs");
  const programs = fs
    .readdirSync(fixtures)
    .filter((file) => file.endsWith(".py") && (!only || only.includes(file)))
    .sort()
    .map((file) => {
      const source = path.join(directory, file);
      fs.copyFileSync(path.join(fixtures, file), source);
      const metadata = JSON.parse(run("python3", ["-I", "-c", verify, source])) as {
        targets: string[];
        gui: boolean;
        stdin: string;
        receiver: string | null;
      };
      return { source, ...metadata };
    });
  if (!programs.length) {
    throw Error(`No Python program matches ${only?.join(", ")}`);
  }
  let staged!: ReturnType<typeof freezePageInputs>;
  const {
    compiler,
    runner,
    worker,
    finish,
    capture,
    sourceRoot,
    addArtifacts,
    verifyInputs
  } = freeze("python", root, directory, run, {
    stageInputs(sdk, inputs) {
      staged = freezePageInputs(root, directory, sdk, inputs);
      // Resolve the reader while Make still has the full source tree.
      const reader = freezeImageReader(root, directory, run);
      const target = path.join(staged.pageRoot, "build/zx-reader.wasm");
      fs.mkdirSync(path.dirname(target), { recursive: true });
      fs.copyFileSync(reader, target);
      staged.pageInputs.push({
        path: "build/zx-reader.wasm",
        sha256: createHash("sha256").update(fs.readFileSync(reader)).digest("hex")
      });
      return () => verifyPageInputs(staged.pageRoot, staged.pageInputs);
    }
  });
  const { pageRoot, pageInputs } = staged;
  environment.ZIRAN_ROOT = sourceRoot;
  // Freeze the C library and process providers once. Their sources,
  // headers and registration unit are part of the Python input capture.
  const host = path.join(directory, "python-host.o");
  run(process.env.CC ?? "cc", [
    "-std=gnu11",
    "-O2",
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    `-I${path.join(directory, "include/src")}`,
    "-r",
    "-nostdlib",
    `-I${pageRoot}/modules/host`,
    `${pageRoot}/modules/host/clib.c`,
    `${pageRoot}/modules/process/command-host.c`,
    `${pageRoot}/tests/coverage/python/providers.c`,
    "-o",
    host
  ]);
  addArtifacts({ python_host: host });
  verifyInputs();
  // The page builder needs the whole SDK, not only the frozen imports.
  let engine: ReturnType<typeof freezeWebEngine> | undefined;
  if (programs.some(({ stdin }) => stdin)) {
    // Input programs run in Node with a shared engine. File creation asks
    // host.identity for ownership even when the program never imports os.
    // Use the frozen host provider in both the normal and cut engines.
    const hostDirectory = path.join(pageRoot, "modules/host");
    const { register, sources } = JSON.parse(
      fs.readFileSync(path.join(hostDirectory, "native.json"), "utf8")
    );
    if (
      typeof register !== "string" ||
      !/^[A-Za-z_]\w*$/.test(register) ||
      !Array.isArray(sources) ||
      !sources.every((file) => /^[\w-]+\.c$/.test(file))
    ) {
      throw Error("Invalid Python web host provider");
    }
    engine = freezeWebEngine(
      pageRoot,
      directory,
      compiler,
      (command, args) =>
        run("env", [
          `ZIRAN_ROOT=${args[0] === "source" ? sourceRoot : pageRoot}`,
          command,
          ...args
        ]),
      {
        seed: 'import { native } from "ziran";\nnative("host.identity")(0);\n',
        engine: ["host.identity"],
        initializers: [register],
        sources: sources.map((file) => path.join(hostDirectory, file)),
        features: []
      }
    );
    addArtifacts({
      web_worker: engine.worker,
      web_module: engine.module,
      web_wasm: engine.wasm
    });
    verifyInputs();
  }
  const inputs = programs.map(({ source }) => ({
    source,
    input: `tests/coverage/python/programs/${path.basename(source)}`
  }));
  if (programs.some(({ receiver }) => receiver)) {
    const input = "tests/coverage/python/observe.py";
    const source = path.join(directory, "observe.py");
    fs.copyFileSync(path.join(root, input), source);
    inputs.push({ source, input });
  }
  for (const { source, input } of inputs) {
    const hash = createHash("sha256").update(fs.readFileSync(source)).digest("hex");
    if (capture.inputs.find((item) => item.path === input)?.sha256 !== hash) {
      throw Error(`Program changed while freezing ${input}`);
    }
  }
  const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
  if (!Number.isSafeInteger(jobs) || jobs < 1 || jobs > availableParallelism()) {
    throw Error("ZIRAN_COVERAGE_JOBS must be between 1 and the number of processors");
  }
  const count = Math.min(jobs, programs.length);
  const finished: { expected: string; results: Result[] }[] = new Array(
    programs.length
  );
  let completed = 0;
  const workers: Worker[] = [];
  const runs = Array.from(
    { length: count },
    (_, index) =>
      new Promise<void>((resolve, reject) => {
        const task = new Worker(new URL("./cases.ts", import.meta.url), {
          workerData: {
            root,
            environment,
            scratch: directory,
            directory: path.join(directory, `cases-${index}`),
            compiler,
            runner,
            worker,
            engine,
            pageRoot,
            pageInputs,
            programs: programs.filter((_, i) => i % count === index)
          }
        });
        workers.push(task);
        let next = index;
        task.on("message", (result: { expected: string; results: Result[] }) => {
          const name = path.basename(programs[next].source);
          finished[next] = result;
          next += count;
          // Report each program at once, so a run that is stopped keeps its results.
          const failed = result.results.find((item) => item.status === "fail");
          process.stderr.write(
            `Python ${++completed}/${programs.length} ${name}: ${failed ? `FAIL ${failed.detail}` : "pass"}\n`
          );
        });
        task.once("error", reject);
        task.once("exit", (code) => {
          if (code !== 0 || next < programs.length) {
            reject(Error(`Python worker ${index} exited early (${code})`));
          } else {
            resolve();
          }
        });
      })
  );
  try {
    await Promise.all(runs);
  } finally {
    await Promise.all(workers.map((task) => task.terminate()));
  }
  const results = finished.flatMap((item) => item.results);
  const reference = [version, ...finished.map((item) => item.expected)];
  return Object.assign(results, { measurement: finish(reference) });
}
