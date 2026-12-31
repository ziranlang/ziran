import { createHash } from "node:crypto";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { isDeepStrictEqual } from "node:util";
import { buildSync } from "esbuild";
import {
  useCExecutor,
  usesAsync,
  usesPage,
  webBindings
} from "../../src/platform/web/execution.ts";
import { decode, type ZxProgram } from "../../src/zx/format.ts";
import { readerSetup } from "../../src/zx/reader.ts";
import { buildNatives } from "../../tools/web/natives.ts";
import { Engine, engineUses } from "../../tools/web/parts.ts";
import { freezeNativeRuntime, nativeLinker } from "./native.ts";

type Run = (command: string, args: string[]) => string;
const hash = (data: Buffer | string) => createHash("sha256").update(data).digest("hex");
const digest = (file: string) => hash(fs.readFileSync(file));
type InputHashes = [string, string][];

function verifyHashes(before: InputHashes, after: InputHashes, message: string) {
  if (isDeepStrictEqual(before, after)) {
    return;
  }
  const prior = new Map(before);
  const current = new Map(after);
  const changed = [...new Set([...prior.keys(), ...current.keys()])].filter(
    (file) => prior.get(file) !== current.get(file)
  );
  const detail = changed.length
    ? changed.join(", ")
    : "input order or multiplicity changed";
  throw Error(`${message}: ${detail}. Rerun measurement.`);
}

// Only the build reads these files. SDK headers and source imports are still
// checked separately when staging and using the language libraries.
export function compilerOnly(file: string) {
  return (
    file.startsWith("src/compiler/") &&
    !file.startsWith("src/compiler/frontends/c99/include/") &&
    !file.startsWith("src/compiler/shared/jvm/") &&
    ![
      "src/compiler/frontends/java/archives.c",
      "src/compiler/frontends/java/numeric.c"
    ].includes(file)
  );
}

// Only drop a module from staging if the compiler is its sole consumer.
// Re-evaluate the list on each capture so new runtime dependencies are visible.
export function stagedInputs(snapshot: {
  inputs: { path: string; sha256: string }[];
  compiler_modules?: string[];
}) {
  const built = new Set(snapshot.compiler_modules);
  return snapshot.inputs.filter(
    (item) => !item.path.startsWith("modules/") || !built.has(item.path)
  );
}

// Make decides which targets need rebuilding. Never rerun a measurement or
// swallow a failed build. Only source drift during staging starts another round.
export function freezeTools<T extends { inputs: { path: string; sha256: string }[] }>(
  capture: () => T,
  build: () => void,
  compiler: string
) {
  const hashes = (snapshot: T): InputHashes =>
    snapshot.inputs.map(({ path, sha256 }) => [path, sha256]);
  let before = capture();
  for (let round = 1; ; round++) {
    build();
    const binary = digest(compiler);
    const after = capture();
    const previous = hashes(before),
      current = hashes(after);
    if (isDeepStrictEqual(previous, current)) {
      return {
        capture: after,
        verifyCompiler() {
          if (digest(compiler) !== binary) {
            throw Error("Frozen compiler changed after the build");
          }
        }
      };
    }
    // A driver or fixture may have been read before capture. It cannot be
    // refreshed by Make, so always report that change immediately.
    const fixed = ([file]: [string, string]) => !/^(src|modules)\//.test(file);
    verifyHashes(
      round === 4 ? previous : previous.filter(fixed),
      round === 4 ? current : current.filter(fixed),
      "Inputs changed while building coverage tools"
    );
    before = after;
  }
}

// The CLI imports the profiles at startup. Match those bytes to the capture
// and to the bundle and reference generators before starting any program.
const driver = (file: string) =>
  file === "tests/coverage/run.ts" ||
  /^tests\/coverage\/(javascript|typescript)\/[^/]+\.ts$/.test(file);

export function typeScriptDrivers(root: string): InputHashes {
  const files = ["tests/coverage/run.ts"];
  for (const dir of ["tests/coverage/javascript", "tests/coverage/typescript"]) {
    for (const name of fs.readdirSync(path.join(root, dir))) {
      const file = `${dir}/${name}`;
      if (driver(file)) {
        files.push(file);
      }
    }
  }
  return files.sort().map((file) => [file, digest(path.join(root, file))]);
}

export function sealTypeScriptInputs<T extends { evidence: () => string }>(
  root: string,
  directory: string,
  inputs: { path: string; sha256: string }[],
  loaded: InputHashes,
  prepare: () => T
) {
  const captured: InputHashes = inputs
    .filter((item) => driver(item.path))
    .map((item) => [item.path, item.sha256]);
  verifyHashes(loaded, captured, "TypeScript drivers changed before capture");
  verifyHashes(
    captured,
    typeScriptDrivers(root),
    "TypeScript drivers changed while preparing cases"
  );
  const library = prepare();
  // The hardware profile has a separate oracle. Keep the exact prepared file
  // list since console and upstream cases create unrelated files later on.
  const files: string[] = [];
  for (const dir of ["", "hardware"]) {
    const base = path.join(directory, dir);
    if (!fs.existsSync(base)) {
      continue;
    }
    for (const name of fs.readdirSync(base)) {
      if (
        /\.tsx?$/.test(name) ||
        ["data.json", "package.json", "tsconfig.json"].includes(name)
      ) {
        files.push(path.join(dir, name));
      }
    }
  }
  files.sort();
  function fingerprint() {
    const cases = files.map((file) => [file, digest(path.join(directory, file))]);
    return hash(JSON.stringify([cases, hash(library.evidence())]));
  }
  const sha256 = fingerprint();
  return {
    library,
    sha256,
    // No further profile modules are resolved from the checkout. Even a
    // newly added driver cannot enter the already bundled program graph.
    isDriver: driver,
    verify() {
      if (fingerprint() !== sha256) {
        throw Error("TypeScript cases changed during measurement");
      }
    }
  };
}

const liveInputs = (
  suite: string,
  snapshot: Parameters<typeof stagedInputs>[0]
): InputHashes =>
  stagedInputs(snapshot)
    .filter(
      (item) =>
        item.path.startsWith("modules/") ||
        item.path.startsWith("node_modules/playwright-core/") ||
        (suite === "react" && !compilerOnly(item.path)) ||
        item.path.startsWith("src/compiler/frontends/c99/include/") ||
        item.path === "src/compiler/shared/jvm/tables.bin" ||
        (suite === "typescript" &&
          (item.path.startsWith("tests/coverage/javascript/") ||
            item.path.startsWith("node_modules/typescript-reference/") ||
            item.path.startsWith("tests/coverage/conformance/"))) ||
        item.path.startsWith(`tests/coverage/${suite}/`)
    )
    .map((item) => [item.path, item.sha256]);

export function freezePythonImports(
  root: string,
  directory: string,
  inputs: { path: string; sha256: string }[]
) {
  return freezeSdkImports(root, directory, inputs, "Python");
}

// Drivers resolve imports through ZIRAN_ROOT. Check the complete set of
// captured paths and bytes again when the last executor finishes.
export function freezeSdkImports(
  root: string,
  directory: string,
  inputs: { path: string; sha256: string }[],
  profile: "Android" | "Java" | "Python" | "TypeScript" | "JavaScript",
  archives = false
) {
  const sdk = path.join(directory, `${profile.toLowerCase()}-sdk`);
  const isImport = (name: string) =>
    name.startsWith("modules/") ||
    name.startsWith("src/compiler/frontends/c99/include/") ||
    (profile === "Python" && name === "src/compiler/shared/jvm/tables.bin") ||
    ((profile === "Android" || profile === "Java") &&
      (((archives || profile === "Java") &&
        name === "src/compiler/frontends/java/archives.c") ||
        name === "src/compiler/shared/jvm/calendar.c" ||
        name === "src/compiler/shared/jvm/tables.bin" ||
        name === "src/compiler/frontends/java/numeric.c")) ||
    (profile === "Python" && name === "tests/coverage/pylibs/java_values.c");
  const imported = inputs.filter((item) => isImport(item.path));
  for (const item of imported) {
    const target = path.join(sdk, item.path);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.copyFileSync(path.join(root, item.path), target);
  }
  const names = imported.map((item) => item.path).sort();
  function verify() {
    const actual = fs
      .readdirSync(sdk, { recursive: true, encoding: "utf8" })
      .filter((file) => !fs.lstatSync(path.join(sdk, file)).isDirectory())
      .map((file) => file.split(path.sep).join("/"))
      .sort();
    if (!isDeepStrictEqual(names, actual)) {
      throw Error(`${profile} SDK import inventory changed during measurement`);
    }
    for (const item of imported) {
      const file = path.join(sdk, item.path);
      if (!fs.lstatSync(file).isFile() || digest(file) !== item.sha256) {
        throw Error(`${profile} SDK import changed: ${item.path}`);
      }
    }
  }
  verify();
  return { sdk, isImport, verify, sha256: hash(JSON.stringify(imported)) };
}

// Images using the DOM need a page. Bundle the same web Runtime
// and production reader inside the measured worker so it reads no SDK source
// while executing a test in the browser.
function pageRuntime(root: string) {
  return buildSync({
    stdin: {
      resolveDir: root,
      contents:
        readerSetup() +
        `
      import { decode } from "./src/zx/format.ts";
      import { Runtime } from "./src/platform/web/runtime.ts";
      import { prepareNatives } from "./src/platform/web/native.ts";
      globalThis.runImage = async (bytes, asyncTest, engine) => {
        let output = "", complete;
        const finished = asyncTest && new Promise(resolve => { complete = resolve; });
        const runtime = new Runtime(decode(bytes), {
          write(text, kind) {
            output += kind === "line" ? text + "\\n" : text;
            if (complete && kind === "line" && text.startsWith("Test262:AsyncTest")) {
              complete();
            }
          }
        });
        if (engine) {
          // Keep the C engine and give its frame requests a real browser clock.
          const url = URL.createObjectURL(new Blob([engine.source], {type: "text/javascript"}));
          try {
            const factory = (await import(url)).default;
            const natives = await prepareNatives(
              options => factory({...options, wasmBinary: engine.binary, locateFile: () => url}),
              () => runtime, bytes
            );
            runtime.native = natives.native;
            await natives.start();
            return output;
          } finally {
            URL.revokeObjectURL(url);
          }
        }
        const detach = runtime.attachDocument();
        let timer, failed;
        try {
          if (!asyncTest) {
            await runtime.start();
            return output;
          }
          // Entry can return before $DONE. Keep the document through the
          // microtask checkpoint so extra output is seen by the validator.
          const failure = new Promise((_, reject) => {
            failed = event => reject(event.reason ?? event.error ?? Error(event.message));
            addEventListener("error", failed);
            addEventListener("unhandledrejection", failed);
            timer = setTimeout(() => reject(Error("Missing Test262 $DONE")), 20000);
          });
          const run = async () => {
            await runtime.start();
            await finished;
            await new Promise(resolve => setTimeout(resolve, 0));
            return output;
          };
          return await Promise.race([failure, run()]);
        } finally {
          if (failed) {
            clearTimeout(timer);
            removeEventListener("error", failed);
            removeEventListener("unhandledrejection", failed);
          }
          detach();
        }
      };`
    },
    loader: { ".wasm": "binary" },
    bundle: true,
    platform: "browser",
    format: "esm",
    write: false
  }).outputFiles[0].text;
}

// The unbundled worker threads decode images to choose the native and web
// hosts. Resolve the production verifier before switching to the guest SDK.
export function freezeImageReader(root: string, directory: string, run: Run) {
  const file = path.join(directory, "image-reader.wasm");
  const source = run(process.execPath, [
    path.join(root, "tools/web/reader.mjs")
  ]).trim();
  fs.copyFileSync(source, file);
  return file;
}

// Include the verifier in the worker digest. A later compiler rebuild must not
// change how a frozen suite decodes its images or require Make in a child.
export function freezeWorker(
  root: string,
  entry: string,
  outfile: string,
  page = false
) {
  buildSync({
    define: {
      __ZIRAN_PAGE_RUNTIME__: page ? JSON.stringify(pageRuntime(root)) : "undefined"
    },
    stdin: {
      resolveDir: root,
      contents: readerSetup() + `await import(${JSON.stringify(entry)});`
    },
    loader: { ".wasm": "binary" },
    bundle: true,
    platform: "node",
    target: "node22",
    format: "esm",
    outfile
  });
}

// A web build takes only the parts of the engine that its program needs. A suite runs
// all its images on one engine, so build that from a program with patterns and waiting
// that opens other images: such a program gets every part.
export function freezeWebEngine(
  root: string,
  dir: string,
  compiler: string,
  run: (command: string, args: string[]) => unknown,
  provider?: {
    seed: string;
    engine: string[];
    initializers: string[];
    sources: string[];
    features: string[];
  }
) {
  const output = path.join(dir, "web-engine");
  const image = output + ".zx";
  const worker = output + "-worker.mjs";
  fs.writeFileSync(
    output + ".ts",
    'import { service } from "ziran";\nservice("apps");\n' +
      (provider?.seed ?? "") +
      'async function ready() {\n  return /ready/.test(await "ready");\n}\nready();\n'
  );
  run(compiler, ["source", output + ".ts", "-o", image]);
  run(compiler, ["build", image, "--target", "web", "-o", output]);
  freezeWorker(root, path.join(root, "tests/coverage/web-engine.ts"), worker);
  const whole: string[] = [];
  if (process.env.ZIRAN_COVERAGE_CUT === "1") {
    for (const features of [["c-executor"], ["c-executor", "async"]]) {
      const folder = path.join(dir, `web-${features.at(-1)}`);
      fs.mkdirSync(folder);
      buildNatives(root, folder, {
        initializers: provider?.initializers ?? [],
        sources: provider?.sources ?? [],
        includes: [],
        ports: [],
        libraries: [],
        features: [...features, ...(provider?.features ?? [])]
      });
      whole.push(path.join(folder, "native-module"));
    }
  }
  return {
    worker,
    module: output + "-native-module.mjs",
    nativeBindings: provider?.engine,
    wasm: output + ".wasm",
    whole
  };
}

// The engine with only what this image needs, as its web build has it.
function cutEngine(
  image: string,
  program: ZxProgram,
  bindings: ReturnType<typeof webBindings>,
  whole: string[]
) {
  const from = whole[usesAsync(program, bindings) ? 1 : 0];
  const uses = engineUses(program, bindings, { hosted: false, live: true });
  const folder = path.join(path.dirname(image), "cut");
  fs.mkdirSync(folder, { recursive: true });
  const module = path.join(folder, "native-module.mjs");
  fs.copyFileSync(from + ".mjs", module);
  engines.set(from, engines.get(from) ?? new Engine(fs.readFileSync(from + ".wasm")));
  fs.writeFileSync(
    path.join(folder, "native-module.wasm"),
    engines.get(from)!.cutFor(uses).bytes
  );
  return module;
}

const engines = new Map<string, Engine>();

// Node arguments that run an image on the engine its web build picks. With
// ZIRAN_COVERAGE_CUT=1 each image gets an engine of its own.
export function webArguments(
  image: string,
  worker: string[],
  engine: {
    worker: string;
    module: string;
    wasm?: string;
    whole: string[];
    nativeBindings?: string[];
  },
  pageHost = false,
  secureContext = false
) {
  const program = decode(fs.readFileSync(image));
  const bindings = webBindings(program);
  if (!useCExecutor(bindings, false, engine.nativeBindings)) {
    return [...worker, image];
  }
  const { whole } = engine;
  const module = whole.length
    ? cutEngine(image, program, bindings, whole)
    : engine.module;
  // The document timer builtin also serves pages with no DOM imports. Node
  // can run ordinary timers, but the display must supply animation frames.
  if (
    pageHost &&
    (secureContext ||
      (bindings.builtins.has(56) && program.strings.includes("requestAnimationFrame")))
  ) {
    const wasm = whole.length
      ? path.join(path.dirname(module), "native-module.wasm")
      : engine.wasm;
    if (!wasm) {
      throw Error("Missing WebAssembly engine for browser execution");
    }
    return [...worker, image, "--web-engine", module, wasm];
  }
  return [engine.worker, image, module];
}

type BrowserSuite = "react" | "cui" | "love" | "mui" | "x-charts";

export function freezeUICompiler(
  suite: BrowserSuite,
  root: string,
  dir: string,
  env: NodeJS.ProcessEnv
) {
  const run: Run = (command, args) =>
    execFileSync(command, args, { cwd: root, env, encoding: "utf8", timeout: 180000 });
  return freezeCompiler(suite, root, dir, run);
}

// Direct ZX execution needs the same React value service as the CLI driver.
// Build it once from the package's native service declaration.
function reactService(root: string, dir: string, run: Run) {
  const folder = path.join(root, "modules/react");
  const service = JSON.parse(
    fs.readFileSync(path.join(folder, "service.json"), "utf8")
  );
  const provider = path.join(dir, "react.so");
  const config = path.join(dir, "react.json");
  const flags = run("sh", [
    "tools/native-env",
    "pkg-config",
    "--cflags",
    "--libs",
    ...service.native.packages
  ]);
  run("cc", [
    "-std=gnu11",
    "-O2",
    "-DZIRAN_NATIVE",
    "-fPIC",
    "-shared",
    "-Isrc",
    "-Imodules/host",
    "src/zx/provider_abi.c",
    ...service.native.sources.map((file: string) => path.join(folder, file)),
    ...flags.trim().split(/\s+/),
    "-o",
    provider
  ]);
  fs.writeFileSync(
    config,
    JSON.stringify({
      libraries: [
        {
          path: path.basename(provider),
          name: "react",
          entry: service.prepare,
          html: service.html
        }
      ]
    })
  );
  return { react_provider: provider, react_config: config };
}

// Compiler-only and executable checks use the same input, fixture and result
// checks. The latter also seal the workers before any API case is prepared.
function measurement<T extends { inputs: { path: string; sha256: string }[] }>(
  suite: string,
  root: string,
  dir: string,
  capture: () => T,
  before: T,
  artifacts: Record<string, string>,
  fingerprint: () => Record<string, string>,
  frozenImports?: ReturnType<typeof freezeSdkImports>,
  verifyStaged?: () => void,
  workers?: Record<string, string>
) {
  let cases: ReturnType<typeof sealTypeScriptInputs> | undefined;
  return {
    sealTypeScript<T extends { evidence: () => string }>(
      loaded: InputHashes,
      prepare: () => T
    ) {
      if (
        suite !== "typescript" ||
        (workers && (!workers.api_worker || !workers.browser_reference)) ||
        cases
      ) {
        throw Error(
          "Expected frozen TypeScript program and reference workers before sealing cases"
        );
      }
      const sealed = sealTypeScriptInputs(root, dir, before.inputs, loaded, prepare);
      cases = sealed;
      return sealed.library;
    },
    sourceRoot: frozenImports?.sdk ?? root,
    capture: before,
    finish(reference: string[] | string[][]) {
      if (suite === "typescript" && !cases) {
        throw Error("Missing sealed TypeScript cases");
      }
      if (!isDeepStrictEqual(artifacts, fingerprint())) {
        throw Error(`${suite} execution artifacts changed during measurement`);
      }
      frozenImports?.verify();
      verifyStaged?.();
      cases?.verify();
      const remaining = (snapshot: typeof before) =>
        liveInputs(suite, snapshot).filter(
          ([file]) => !frozenImports?.isImport(file) && !cases?.isDriver(file)
        );
      verifyHashes(
        remaining(before),
        remaining(capture()),
        `${suite} imported sources changed during measurement`
      );
      return {
        ...(frozenImports ? { frozen_imports_sha256: frozenImports.sha256 } : {}),
        capture: before,
        capture_sha256: hash(JSON.stringify(before)),
        artifacts: {
          ...artifacts,
          ...(cases ? { typescript_cases: cases.sha256 } : {}),
          reference: hash(JSON.stringify(reference))
        },
        validated_before_and_after_freeze: true,
        artifacts_stable: true,
        imports_stable: true
      };
    }
  };
}

// Snapshot the programs actually used by each comparison. HTML also runs
// isolated C probes and executes compiled images with the DOM provider.
export function freezeCompiler(
  suite: "xml" | "html" | "typescript" | BrowserSuite,
  root: string,
  dir: string,
  run: Run,
  probes?: () => Record<string, string>
) {
  function capture() {
    const file = path.join(dir, "inputs.json");
    run("python3", ["scripts/site_coverage.py", "capture", suite, "--output", file]);
    return JSON.parse(fs.readFileSync(file, "utf8"));
  }
  const build = path.resolve(root, process.env.BUILD_DIR ?? "build");
  const targets: Record<string, string> = { compiler: "ziran-compile" };
  if (suite === "html" || suite === "react") {
    targets.runner = "ziran-run";
    for (const provider of ["zx-html.so", "zx-modules.so"]) {
      targets[provider] = provider;
    }
  }
  const files: Record<string, string> = {};
  const staged = freezeTools(
    capture,
    () => {
      run("make", [
        "-s",
        "-j1",
        `BUILD_DIR=${build}`,
        ...Object.values(targets).map((name) => path.join(build, name))
      ]);
      Object.assign(files, probes?.());
      if (suite === "react") {
        Object.assign(files, reactService(root, dir, run));
      }
      for (const [key, name] of Object.entries(targets)) {
        const file = path.join(dir, name);
        fs.copyFileSync(path.join(build, name), file);
        files[key] = file;
      }
    },
    path.join(dir, targets.compiler)
  );
  staged.verifyCompiler();
  const before = staged.capture;
  const fingerprint = () =>
    Object.fromEntries(Object.entries(files).map(([key, file]) => [key, digest(file)]));
  const imports =
    suite === "typescript"
      ? freezeSdkImports(root, dir, stagedInputs(before), "TypeScript")
      : undefined;
  return {
    ...measurement(
      suite,
      root,
      dir,
      capture,
      before,
      fingerprint(),
      fingerprint,
      imports
    ),
    compiler: files.compiler,
    files
  };
}

// Use the same compiler, portable runner and native headers for every example,
// even when another build updates the checkout during the comparisons.
export function freeze(
  suite:
    | "c"
    | "java"
    | "go"
    | "go-stdlib"
    | "kotlin"
    | "python"
    | "raylib"
    | "raygui"
    | "direct2d"
    | "typescript"
    | "ip"
    | "json"
    | "xml"
    | "re"
    | "pathlib"
    | "collections"
    | "datetime"
    | "struct"
    | "random"
    | "requests"
    | "numpy"
    | "itertools"
    | "argparse"
    | "tkinter",
  root: string,
  dir: string,
  run: Run,
  options: {
    audio?: boolean;
    webTransport?: boolean;
    pythonLibrary?: boolean;
    androidSdk?: boolean | "archives";
    stageInputs?: (
      sdk: string,
      inputs: { path: string; sha256: string }[]
    ) => () => void;
  } = {}
) {
  function capture() {
    const file = path.join(dir, "inputs.json");
    run("python3", ["scripts/site_coverage.py", "capture", suite, "--output", file]);
    return JSON.parse(fs.readFileSync(file, "utf8")) as {
      inputs: { path: string; sha256: string }[];
    };
  }
  // The runner loads service providers relative to its own executable. Keep
  // the HTTP provider declared by the Python requests module with this copy.
  const providers: string[] = [];
  // DOM-backed Web APIs load the HTML provider beside the frozen runner.
  // Include it in the same before/after artifact hashes as the executable.
  if (suite === "typescript" || suite === "python") {
    // Temporal also loads the native module provider through the ZX runner.
    providers.push("zx-html.so", "zx-modules.so");
  }
  if (suite === "typescript" && options.webTransport) {
    providers.push("libzx-webtransport.so");
  }
  if (suite === "c" || suite === "python" || suite === "go-stdlib") {
    providers.push("zx-process.so");
  }
  if (suite === "python" || suite === "requests") {
    providers.push("zx-http.so");
  }
  if (
    [
      "go-stdlib",
      "ip",
      "json",
      "re",
      "pathlib",
      "collections",
      "datetime",
      "struct",
      "random",
      "requests",
      "numpy",
      "itertools",
      "argparse",
      "tkinter"
    ].includes(suite)
  ) {
    providers.push("zx-modules.so");
  }
  const make = providers.length
    ? ["sh", path.join(root, "tools/native-env"), "make"]
    : ["make"];
  const build = path.resolve(root, process.env.BUILD_DIR ?? "build");
  const compiler = path.join(dir, "ziran-compile");
  const runner = path.join(dir, "ziran-run");
  const worker = path.join(dir, "portable.mjs");
  const tools = freezeTools(
    capture,
    () => {
      run(make[0], [
        ...make.slice(1),
        "-s",
        "-j1",
        `BUILD_DIR=${build}`,
        "CLI_RUNNER_PROVIDERS=",
        path.join(build, "ziran-compile"),
        path.join(build, "ziran-run"),
        ...providers.map((file) => path.join(build, file))
      ]);
      for (const file of providers) {
        fs.copyFileSync(path.join(build, file), path.join(dir, file));
      }
      fs.copyFileSync(path.join(build, "ziran-compile"), compiler);
      fs.copyFileSync(path.join(build, "ziran-run"), runner);
    },
    compiler
  );
  const before = tools.capture;
  const staged = stagedInputs(before);
  const frozenImports = options.androidSdk
    ? freezeSdkImports(root, dir, staged, "Android", options.androidSdk === "archives")
    : suite === "python" || options.pythonLibrary
      ? freezePythonImports(root, dir, staged)
      : suite === "typescript"
        ? freezeSdkImports(root, dir, staged, "TypeScript")
        : suite === "java"
          ? freezeSdkImports(root, dir, staged, "Java")
          : undefined;
  freezeWorker(
    root,
    path.join(root, "tests/coverage/portable.ts"),
    worker,
    suite === "typescript"
  );
  // Module headers keep their repo-relative includes (src headers reach them
  // through ../modules), so the frozen include tree copies both roots. The
  // capture misses headers the runtime reaches only through its own include
  // graph, so the Makefile's declared header list stages alongside it.
  const declared = [
    ...fs
      .readFileSync(path.join(root, "Makefile"), "utf8")
      .matchAll(/^ZX_HEADERS\s*(?::=|\+=)\s*(.+)$/gm)
  ].flatMap((match) => match[1].trim().split(/\s+/));
  // The start file brings the timers, which read the interface headers.
  declared.push(
    ...fs
      .readdirSync(path.join(root, "src/ui"), { recursive: true, encoding: "utf8" })
      .filter((file) => file.endsWith(".h"))
      .map((file) => "src/ui/" + file)
  );
  const captured = new Map(staged.map((item) => [item.path, item.sha256]));
  const headers = [
    ...staged.filter(
      (item) =>
        !compilerOnly(item.path) &&
        (item.path.startsWith("src/") || item.path.startsWith("modules/")) &&
        // modules/host/x11_device.h includes this C file as a private implementation.
        (/\.(h|inc|def|generic)$/.test(item.path) ||
          item.path === "src/platform/x11/gpu.c")
    ),
    ...declared
      .filter(
        (item) =>
          (item.startsWith("src/") || item.startsWith("modules/")) &&
          /\.(h|inc|def|generic)$/.test(item) &&
          !captured.has(item)
      )
      .map((item) => ({ path: item, sha256: "" }))
  ];
  const include = path.join(dir, "include");
  for (const item of headers) {
    const file = path.join(include, item.path);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.copyFileSync(path.join(root, item.path), file);
    if (item.sha256 && digest(file) !== item.sha256) {
      throw Error(`Header changed while freezing: ${item.path}`);
    }
  }
  const includes = path.join(include, "src");
  const http =
    suite === "requests"
      ? JSON.parse(
          fs.readFileSync(path.join(root, "modules/http/service.json"), "utf8")
        )
      : undefined;
  const httpSources = http
    ? run("python3", ["tools/runner/sources.py", "native", "modules/http/service.json"])
        .trim()
        .split(/\r?\n/)
    : [];
  const audio = options.audio
    ? JSON.parse(fs.readFileSync(path.join(root, "modules/audio/service.json"), "utf8"))
    : undefined;
  const audioSources = audio
    ? run("python3", [
        "tools/runner/sources.py",
        "native",
        "modules/audio/service.json",
        "modules/files/native.json"
      ])
        .trim()
        .split(/\r?\n/)
    : [];
  const windowService =
    suite === "raylib"
      ? JSON.parse(
          fs.readFileSync(path.join(root, "modules/host/service.json"), "utf8")
        )
      : undefined;
  const windowSources = windowService
    ? run("python3", ["tools/runner/sources.py", "native", "modules/host/service.json"])
        .trim()
        .split(/\r?\n/)
    : [];
  const packageFlags = (kind: string, service = audio) =>
    run("sh", [
      path.join(root, "tools/native-env"),
      "pkg-config",
      kind,
      ...service.native.packages
    ])
      .trim()
      .split(/\s+/)
      .filter(Boolean);
  const httpFlags = http ? packageFlags("--cflags", http) : [];
  const httpLibraries = http ? packageFlags("--libs", http) : [];
  const audioFlags = audio
    ? ["-Imodules/host", "-Imodules/files", ...packageFlags("--cflags"), "-pthread"]
    : [];
  const audioLibraries = audio ? [...packageFlags("--libs"), "-pthread", "-ldl"] : [];
  const audioProvider = path.join(dir, "zx-audio.so");
  if (audio) {
    run(process.env.CC ?? "cc", [
      "-std=gnu11",
      "-O2",
      "-fPIC",
      "-shared",
      `-I${includes}`,
      ...audioFlags,
      "src/zx/provider_abi.c",
      ...audioSources,
      ...audioLibraries,
      "-lm",
      "-o",
      audioProvider
    ]);
  }
  const windowProvider = path.join(dir, "zx-window.so");
  const windowFlags = windowService ? packageFlags("--cflags", windowService) : [];
  const windowLibraries = windowService ? packageFlags("--libs", windowService) : [];
  if (windowService) {
    run(process.env.CC ?? "cc", [
      "-std=gnu11",
      "-O2",
      "-fPIC",
      "-shared",
      `-I${includes}`,
      "-Imodules/host",
      ...windowFlags,
      "src/zx/provider_abi.c",
      ...windowSources,
      ...windowLibraries,
      "-lm",
      "-o",
      windowProvider
    ]);
  }
  // Path operations consult the process identity even for local files.
  const pathServices = ["c", "pathlib", "numpy", "argparse"].includes(suite);
  const buildRuntime = freezeNativeRuntime(
    root,
    dir,
    run,
    includes,
    [
      ...httpSources,
      ...audioSources,
      ...windowSources,
      ...(suite === "python" || suite === "go-stdlib" || pathServices
        ? ["modules/time/clock-host.c"]
        : []),
      ...(suite === "go-stdlib" || pathServices
        ? [
            "modules/process/command-host.c",
            "modules/host/clib.c",
            pathServices
              ? "tests/coverage/python/providers.c"
              : "tests/coverage/go-stdlib/services.c"
          ]
        : []),
      ...(audio ||
      http ||
      suite === "typescript" ||
      suite === "python" ||
      suite === "go-stdlib" ||
      pathServices
        ? ["modules/host/services.c"]
        : [])
    ],
    [
      ...audioFlags,
      ...windowFlags,
      ...httpFlags,
      ...(suite === "go-stdlib" || pathServices ? ["-Imodules/host"] : [])
    ]
  );
  const hashes = (snapshot: typeof before): InputHashes =>
    stagedInputs(snapshot)
      .filter((item) => !compilerOnly(item.path))
      .map((item) => [item.path, item.sha256]);
  function verifyInputs(phase: string) {
    tools.verifyCompiler();
    verifyHashes(
      hashes(before),
      hashes(capture()),
      `${suite} inputs changed while ${phase}`
    );
  }
  const verifyStaged = options.stageInputs?.(frozenImports?.sdk ?? root, staged);
  verifyInputs("freezing the compiler and runtimes");
  const runtime = buildRuntime();
  const standalone = nativeLinker(
    dir,
    run,
    compiler,
    includes,
    runtime,
    pathServices
      ? "python_coverage_register"
      : suite === "go-stdlib"
        ? "prepare_go_services"
        : (audio?.prepare ?? http?.prepare),
    [...audioLibraries, ...windowLibraries, ...httpLibraries]
  );
  const htmlNative =
    suite === "typescript"
      ? nativeLinker(dir, run, compiler, includes, runtime, undefined, [], true)
      : undefined;
  const native = (image: string) =>
    htmlNative && usesPage(webBindings(decode(fs.readFileSync(image))))
      ? htmlNative(image)
      : standalone(image);
  const windowNative = windowService
    ? nativeLinker(dir, run, compiler, includes, runtime, windowService.prepare, [
        ...audioLibraries,
        ...windowLibraries
      ])
    : undefined;
  const extraPaths: Record<string, string> = audio
    ? {
        audio_provider: audioProvider,
        ...(windowService ? { window_provider: windowProvider } : {})
      }
    : {};
  if (suite === "go-stdlib") {
    const addon = path.join(dir, "descriptors.node");
    run(process.env.CC ?? "cc", [
      "-std=gnu11",
      "-O2",
      "-fPIC",
      "-shared",
      "-I/usr/include/node",
      "modules/process/node-descriptors.c",
      "-o",
      addon
    ]);
    extraPaths["descriptors.node"] = addon;
  }
  const fingerprint = () => ({
    compiler: digest(compiler),
    runner: digest(runner),
    ...Object.fromEntries(
      providers.map((file) => [file, digest(path.join(dir, file))])
    ),
    worker: digest(worker),
    native_runtime: digest(runtime),
    ...Object.fromEntries(
      Object.entries(extraPaths).map(([name, file]) => [name, digest(file)])
    ),
    native_headers: hash(
      JSON.stringify(
        headers.map((item) => [item.path, digest(path.join(include, item.path))])
      )
    )
  });
  const artifacts = fingerprint();
  return {
    ...measurement(
      suite,
      root,
      dir,
      capture,
      before,
      artifacts,
      fingerprint,
      frozenImports,
      verifyStaged,
      extraPaths
    ),
    compiler,
    runner,
    worker,
    native,
    ...(audio ? { audioProvider } : {}),
    windowNative,
    windowProvider,
    verifyInputs() {
      if (verifyStaged) {
        tools.verifyCompiler();
        frozenImports?.verify();
        verifyStaged();
      } else {
        verifyInputs("preparing execution artifacts");
      }
    },
    addArtifacts(paths: Record<string, string>) {
      for (const [name, file] of Object.entries(paths)) {
        if (name in artifacts) {
          throw Error(`Duplicate artifact ${name}`);
        }
        extraPaths[name] = file;
        Object.assign(artifacts, { [name]: digest(file) });
      }
    }
  };
}
