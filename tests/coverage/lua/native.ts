import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { createHash } from "node:crypto";
import { execFileSync, spawn, spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
const script = fileURLToPath(import.meta.url);
// The limit for each tool call, as when the batch ran them one at a time.
const timeout = 600000;

type Optimization = "-O0" | "-O2";

// Give each image a private copy of the compiled host and its global bindings.
// Every invocation still starts a separate process and calls exactly one entry.
// The build runs in a child process, so this call stays synchronous while up
// to buildJobs() images compile at once.
export function nativeBatch(
  images: string[],
  directory: string,
  optimization: Optimization = "-O2",
  compiler = path.resolve(root, process.env.BUILD_DIR ?? "build", "ziran-compile"),
  frozen?: string
) {
  // The check below then proves that this build linked the executable.
  const binary = path.join(directory, "lua-native");
  fs.rmSync(binary, { force: true });
  const result = spawnSync(
    process.execPath,
    [
      "--disable-warning=ExperimentalWarning",
      script,
      directory,
      optimization,
      compiler,
      ...(frozen ? [frozen] : [])
    ],
    {
      cwd: root,
      input: JSON.stringify(images),
      encoding: "utf8",
      maxBuffer: 64 * 1024 * 1024
    }
  );
  if (result.error || result.status !== 0) {
    throw (
      result.error ??
      Error(result.stderr || `native batch build exited ${result.status}`)
    );
  }
  if (!fs.existsSync(binary)) {
    throw Error("native batch build produced no executable");
  }
  if (process.env.ZIRAN_BUILD_TIMINGS === "1") {
    process.stderr.write(result.stderr);
  }
  return binary;
}

// The native object cache's limit (worker_limit in tools/compiler-cache.py):
// at most four, and never more than the usable CPUs, ZIRAN_BUILD_JOBS or an
// explicit make -jN.
export function buildJobs(environment: NodeJS.ProcessEnv = process.env) {
  let jobs = Math.min(4, os.availableParallelism());
  const setting = environment.ZIRAN_BUILD_JOBS;
  if (setting !== undefined) {
    if (!/^[1-9][0-9]*$/.test(setting)) {
      throw Error("ZIRAN_BUILD_JOBS must be a positive integer");
    }
    jobs = Math.min(jobs, Number(setting));
  }
  for (const flag of (environment.MAKEFLAGS ?? "").split(/\s+/)) {
    const match = /^(?:-j|--jobs=)([1-9][0-9]*)$/.exec(flag);
    if (match) {
      jobs = Math.min(jobs, Number(match[1]));
    }
  }
  return jobs;
}

function run(executable: string, args: string[]) {
  return new Promise<string>((resolve, reject) => {
    const child = spawn(executable, args, {
      cwd: root,
      env: { ...process.env, ZIRAN_ROOT: root },
      timeout,
      stdio: ["ignore", "ignore", "pipe"]
    });
    const errors: Buffer[] = [];
    child.stderr.on("data", (chunk: Buffer) => errors.push(chunk));
    child.on("error", reject);
    child.on("close", (status, signal) => {
      const stderr = Buffer.concat(errors).toString("utf8");
      if (status === 0) {
        resolve(stderr);
      } else {
        reject(
          Error(
            stderr ||
              (signal
                ? `native batch build stopped ${executable} with ${signal}`
                : `native batch build exited ${status}`)
          )
        );
      }
    });
  });
}

// Start tasks in index order, at most `jobs` at once. After a failure no new
// task starts. Every earlier task has started by then, so once the running
// ones finish, the first failure in index order is the one a sequential build
// would have reported.
async function inOrder(
  count: number,
  jobs: number,
  task: (index: number) => Promise<void>
) {
  const failures = new Map<number, unknown>();
  let next = 0;
  async function worker() {
    while (next < count && !failures.size) {
      const index = next++;
      try {
        await task(index);
      } catch (error) {
        failures.set(index, error);
      }
    }
  }
  await Promise.all(Array.from({ length: Math.min(jobs, count) }, worker));
  if (failures.size) {
    throw failures.get(Math.min(...failures.keys()));
  }
}

function registration(file: string, name: string) {
  const descriptor = JSON.parse(fs.readFileSync(path.join(root, file), "utf8"));
  if (!/^[A-Za-z_]\w*$/.test(descriptor.register)) {
    throw Error(`invalid ${name} native registration function`);
  }
  return descriptor;
}

// The project's native object cache, named like the driver's
// package_project_cache(): <cache home>/ziran/projects/<checkout hash>.
function objectCache() {
  const configured = process.env.XDG_CACHE_HOME;
  const home =
    configured && path.isAbsolute(configured)
      ? configured
      : path.join(os.homedir(), ".cache");
  const project = createHash("sha256").update(fs.realpathSync(root)).digest("hex");
  return path.join(home, "ziran/projects", project, "compiler/native");
}

export async function prepareHost(
  directory: string,
  optimization: Optimization = "-O2"
) {
  // The io and os families reach the C library through the host natives.
  const host = registration("modules/host/native.json", "host");
  const compiler = registration("modules/lua/native.json", "lua");
  const sources = execFileSync(
    "python3",
    ["tools/runner/sources.py", "native", "modules/lua/native.json"],
    { cwd: root, encoding: "utf8", timeout }
  )
    .trim()
    .split(/\s+/);
  // The checked-in Makefile supplies the same core used by the production host.
  const core = execFileSync(
    "make",
    [
      "-s",
      "--no-print-directory",
      "--eval=lua-coverage-sources: ; @echo $(ZX_CORE) $(ZX_POSIX_HOST) $(ZX_JSON_HOST)",
      "lua-coverage-sources"
    ],
    { cwd: root, encoding: "utf8", timeout }
  )
    .trim()
    .split(/\s+/);
  if (
    !core.length ||
    core.some((source) => !/^(?:src|modules)\/[\w/-]+\.c$/.test(source))
  ) {
    throw Error("cannot resolve the production native runtime sources");
  }
  const cc = process.env.CC ?? "cc";
  const flags = [
    "-std=gnu11",
    optimization,
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    "-Isrc"
  ];
  const main = path.join(directory, "native-main.c");
  const hostObject = path.join(directory, "native-host.o");
  const runtime = path.join(directory, "native-runtime.o");
  const plan = path.join(directory, "native-link.json");
  try {
    fs.writeFileSync(
      main,
      '#include "zx/runtime.h"\n' +
        `void ${compiler.register}(ZxRuntime *, void *);\n` +
        `void ${host.register}(ZxRuntime *, void *);\n` +
        "static void coverage_prepare(ZxRuntime *r, void *platform) {\n" +
        `  ${compiler.register}(r, platform);\n` +
        `  ${host.register}(r, platform);\n}\n` +
        "#define ZIRAN_PREPARE_SERVICES coverage_prepare\n" +
        '#include "zx/compiled_main.c"\n'
    );
    await run(cc, [
      ...flags,
      "-r",
      "-nostdlib",
      "src/zx/compiled.c",
      main,
      "-o",
      hostObject
    ]);
    // The runtime and provider units go through the production native object
    // cache. Their keys cover the preprocessed text, compiler and flags, so a
    // changed source or header recompiles; the executable is linked anew.
    fs.writeFileSync(
      plan,
      JSON.stringify([
        [
          cc,
          ...flags,
          "-r",
          "-nostdlib",
          ...core,
          ...sources,
          "src/zx/execute.c",
          "-Imodules/host",
          ...host.sources.map((source: string) =>
            path.resolve(root, "modules/host", source)
          ),
          "-o",
          runtime
        ],
        null
      ])
    );
    await run("python3", [
      path.join(root, "tools/compiler-cache.py"),
      "--native",
      objectCache(),
      plan
    ]);
  } finally {
    fs.rmSync(plan, { force: true });
    fs.rmSync(main, { force: true });
  }
}

async function build(
  images: string[],
  directory: string,
  optimization: Optimization,
  compiler: string,
  frozen?: string
) {
  const started = performance.now();
  const cc = process.env.CC ?? "cc";
  const flags = [
    "-std=gnu11",
    optimization,
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    "-Isrc"
  ];
  const hostObject = path.join(frozen ?? directory, "native-host.o");
  const runtime = path.join(frozen ?? directory, "native-runtime.o");
  const dispatch = path.join(directory, "native-dispatch.c");
  const dispatchObject = path.join(directory, "native-dispatch.o");
  const objects = images.map((_, index) => path.join(directory, `native-${index}.o`));
  const binary = path.join(directory, "lua-native");
  try {
    if (!frozen) {
      await prepareHost(directory, optimization);
    }
    const hosted = performance.now();
    const jobs = buildJobs();
    await inOrder(images.length, jobs, async (index) => {
      const ir = path.join(directory, `native-${index}.ll`);
      const program = path.join(directory, `native-${index}-program.o`);
      const combined = path.join(directory, `native-${index}-combined.o`);
      const entry = `coverage_entry_${index}`;
      try {
        await run(compiler, ["emit-native", images[index], "-o", ir]);
        await run("clang", ["-c", "-O2", "-Wno-override-module", ir, "-o", program]);
        // Resolve host-to-image references before localizing all definitions
        // except the entry. Undefined references still resolve against the
        // common runtime.
        await run(cc, ["-r", "-nostdlib", program, hostObject, "-o", combined]);
        await run("objcopy", [
          "--redefine-sym",
          `main=${entry}`,
          "--keep-global-symbol",
          entry,
          combined,
          objects[index]
        ]);
      } finally {
        for (const file of [ir, program, combined]) {
          fs.rmSync(file, { force: true });
        }
      }
    });
    const compiled = performance.now();
    fs.writeFileSync(
      dispatch,
      "#include <stdlib.h>\n#include <string.h>\n" +
        images.map((_, i) => `int coverage_entry_${i}(void);`).join("\n") +
        "\nint main(int argc, char **argv) {\n  if (argc != 2) return 2;\n" +
        images
          .map(
            (_, i) => `  if (!strcmp(argv[1], "${i}")) return coverage_entry_${i}();`
          )
          .join("\n") +
        "\n  return 2;\n}\n"
    );
    await run(cc, [...flags, "-c", dispatch, "-o", dispatchObject]);
    const linked = await run(cc, [
      ...flags,
      dispatchObject,
      ...objects,
      runtime,
      "-lm",
      "-o",
      binary
    ]);
    if (process.env.ZIRAN_BUILD_TIMINGS === "1") {
      const seconds = (from: number, to: number) => ((to - from) / 1000).toFixed(3);
      process.stderr.write(
        `lua-native-batch: images=${images.length} jobs=${jobs} ` +
          `host=${seconds(started, hosted)}s programs=${seconds(hosted, compiled)}s ` +
          `link=${seconds(compiled, performance.now())}s\n` +
          linked
            .split("\n")
            .filter((line) => line.startsWith("native-build:"))
            .map((line) => line + "\n")
            .join("")
      );
    }
  } finally {
    for (const file of [
      ...(frozen ? [] : [hostObject, runtime]),
      dispatch,
      dispatchObject,
      ...objects
    ]) {
      fs.rmSync(file, { force: true });
    }
  }
}

function invokedDirectly() {
  try {
    return fs.realpathSync(process.argv[1]) === fs.realpathSync(script);
  } catch {
    return false;
  }
}

// `node native.ts DIRECTORY OPTIMIZATION COMPILER` reads the image list from stdin.
if (invokedDirectly()) {
  const [directory, optimization, compiler, frozen] = process.argv.slice(2);
  if (optimization !== "-O0" && optimization !== "-O2") {
    throw Error("usage: native.ts DIRECTORY -O0|-O2 COMPILER < images.json");
  }
  // Node starts children with only their standard streams, so an inherited
  // cache lease descriptor never reaches the tools. The native object cache
  // then takes its own lease, as it does for a production native build.
  delete process.env.ZIRAN_CACHE_LEASE_FD;
  build(
    JSON.parse(fs.readFileSync(0, "utf8")),
    directory,
    optimization,
    compiler,
    frozen
  ).catch((error: unknown) => {
    process.stderr.write(error instanceof Error ? error.message : String(error));
    process.exitCode = 1;
  });
}
