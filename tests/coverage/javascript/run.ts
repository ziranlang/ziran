import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { isDeepStrictEqual } from "node:util";
import { Worker } from "node:worker_threads";
import { availableParallelism } from "node:os";
import { consoleCases } from "../console.ts";
import { libraryProbes, prepareLibrary, runLibrary } from "./library.ts";
import { freezeApiWorker } from "./api-worker.ts";
import {
  checkTest262Inputs,
  lateInput,
  liveInput,
  stagedHashes,
  test262Log
} from "./progress.ts";
import { timeProvider, zoneFingerprint } from "./time-provider.ts";
import { commands } from "./commands.ts";
import {
  compilerOnly,
  stagedInputs,
  freezeTools,
  freezeImageReader,
  freezeSdkImports,
  freezeWebEngine,
  freezeWorker
} from "../freeze.ts";
import { usesWebTransport } from "../typescript/probes.ts";
import { freezeNativeRuntime } from "../native.ts";
import type { ScriptCase } from "../conformance/scripts.ts";
import { prepareReference, type Result } from "../conformance/adapter.ts";

// The CLI imports this module before starting a measurement. Retain the
// driver bytes from module initialization and match them to the first capture.
const driverPath = "tests/coverage/run.ts";
const driver = fs.readFileSync(path.join(import.meta.dirname, "../run.ts"), "utf8");

type Inventory = {
  sources: { version: string; sha256: string }[];
  features: { id: string; category: string }[];
  excluded: { reason?: string; count?: number }[];
};

export async function javascript(
  reference: Inventory,
  scratch: string,
  env: NodeJS.ProcessEnv,
  limit = 256,
  seed = 262,
  only?: string[]
) {
  const root = path.resolve(import.meta.dirname, "../../..");
  // The WebHost resolves the compiler beside the executable for dynamic scripts.
  const compiler = path.join(scratch, "ziran-compile");
  const runner = path.join(scratch, "javascript-run");
  const html = path.join(scratch, "zx-html.so");
  const transport = path.join(scratch, "libzx-webtransport.so");
  const modules = path.join(scratch, "zx-modules.so");
  const worker = path.join(scratch, "javascript-execute.mjs");
  const libraryWorker = path.join(scratch, "javascript-library.mjs");
  const builtins = path.join(scratch, "javascript-reference.js");
  const engine262 = path.join(scratch, "javascript-engine262.mjs");
  const { requireCommand } = commands(root, env);
  const jobs = Number(process.env.ZIRAN_COVERAGE_JOBS ?? 1);
  if (!Number.isSafeInteger(jobs) || jobs < 1 || jobs > availableParallelism()) {
    throw Error(
      "ZIRAN_COVERAGE_JOBS must be a positive integer within the available CPU count"
    );
  }
  const hash = (value: string | Buffer) =>
    createHash("sha256").update(value).digest("hex");
  function capture(name: string) {
    const file = path.join(scratch, name);
    requireCommand("python3", [
      "scripts/site_coverage.py",
      "capture",
      "javascript",
      "--output",
      file
    ]);
    return JSON.parse(fs.readFileSync(file, "utf8"));
  }
  const selected = only && new Set(only);
  const probes = libraryProbes(limit, selected);
  const needsTransport = probes.programs.some(usesWebTransport);
  const tools = freezeTools(
    () => capture("javascript-inputs-before.json"),
    () => {
      requireCommand(
        "make",
        [
          "-s",
          "-j1",
          "build/ziran-compile",
          "build/ziran-run",
          "build/zx-html.so",
          ...(needsTransport ? ["build/libzx-webtransport.so"] : []),
          "build/zx-modules.so"
        ],
        undefined,
        600000
      );
      fs.copyFileSync(path.join(root, "build/ziran-compile"), compiler);
      fs.copyFileSync(path.join(root, "build/ziran-run"), runner);
      // The runner resolves DOM and Temporal providers beside the executable.
      fs.copyFileSync(path.join(root, "build/zx-modules.so"), modules);
      fs.copyFileSync(path.join(root, "build/zx-html.so"), html);
      if (needsTransport) {
        fs.copyFileSync(path.join(root, "build/libzx-webtransport.so"), transport);
      }
    },
    compiler
  );
  const captured = tools.capture;
  if (
    captured.inputs.find((item: { path: string }) => item.path === driverPath)
      ?.sha256 !== hash(driver)
  ) {
    throw Error("Coverage driver changed before JavaScript capture");
  }
  const staged = stagedInputs(captured);
  const imports = freezeSdkImports(root, scratch, staged, "JavaScript");
  // Native cases link in a per-worker directory. Dynamic worker scripts must
  // resolve the same frozen compiler as the interpreter in the parent folder.
  const executionEnv = { ...env, ZIRAN_ROOT: imports.sdk, BUILD_DIR: scratch };
  // The PCRE2 wrapper headers keep repo-relative module includes, so the
  // frozen tree mirrors the modules/ roots they reach.
  const headers = staged.filter(
    (item: { path: string }) =>
      !compilerOnly(item.path) &&
      (item.path.startsWith("src/") || item.path.startsWith("modules/")) &&
      /\.(h|inc|def|generic)$/.test(item.path)
  );
  const frozenRoot = path.join(scratch, "javascript-headers");
  for (const item of headers) {
    const file = path.join(frozenRoot, item.path);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.copyFileSync(path.join(root, item.path), file);
    if (hash(fs.readFileSync(file)) !== item.sha256) {
      throw Error(`Header changed while freezing: ${item.path}`);
    }
  }
  const headerPaths = new Set(headers.map((item: { path: string }) => item.path));
  let checkedDriver = driver;
  function frozenInput(file: string) {
    if (file === driverPath) {
      const current = fs.readFileSync(path.join(root, file), "utf8");
      if (current !== checkedDriver) {
        requireCommand(
          process.execPath,
          [path.join(import.meta.dirname, "driver.ts")],
          JSON.stringify([driver, current])
        );
        checkedDriver = current;
      }
      return true;
    }
    return imports.isImport(file) || headerPaths.has(file);
  }
  // The timers in compiled_main.c include their headers relative to this folder.
  fs.mkdirSync(path.join(frozenRoot, "src/zx/ui"), { recursive: true });
  const pin = JSON.parse(
    fs.readFileSync(
      path.join(import.meta.dirname, "../conformance/sources.json"),
      "utf8"
    )
  ).test262;
  if (
    reference.sources[0].version !== pin.revision ||
    reference.sources[0].sha256 !== pin.archive
  ) {
    throw Error("Refresh the JavaScript inventory for the pinned Test262 revision");
  }
  const exact = selected && [...selected].filter((id) => id.startsWith("test/"));
  const corpusPath = path.join(scratch, "javascript-corpus.json");
  requireCommand(
    "python3",
    [
      path.join(import.meta.dirname, "refresh.py"),
      "--sample",
      corpusPath,
      "--limit",
      String(limit),
      "--seed",
      String(seed),
      ...(exact ? ["--only"] : [])
    ],
    exact && JSON.stringify(exact),
    360000
  );
  const corpus = JSON.parse(fs.readFileSync(corpusPath, "utf8"));
  if (
    corpus.eligible !==
      reference.features.filter(
        (f) => f.id.startsWith("test/") && f.category !== "Outside adapter"
      ).length ||
    (!exact && corpus.cases.length !== Math.min(limit, corpus.eligible)) ||
    JSON.stringify(
      Object.fromEntries(
        reference.excluded.map((item) => [item.reason, item.count]).sort()
      )
    ) !== JSON.stringify(Object.fromEntries(Object.entries(corpus.excluded).sort()))
  ) {
    throw Error(
      "JavaScript inventory and adapter profile disagree; refresh the inventory"
    );
  }
  const syntax = new Set(
    reference.features.filter((f) => f.category === "Syntax errors").map((f) => f.id)
  );
  const resolution = new Set(
    reference.features
      .filter((f) => f.category === "Module resolution errors")
      .map((f) => f.id)
  );
  for (const item of corpus.cases) {
    if (
      syntax.has(item.id) !== Boolean(item.parse) ||
      resolution.has(item.id) !== Boolean(item.resolution)
    ) {
      throw Error(`JavaScript syntax profile mismatch for ${item.id}`);
    }
  }
  if (selected) {
    if (corpus.cases.some(({ id }: { id: string }) => !selected.has(id))) {
      throw Error("Unexpected Test262 case outside exact selection");
    }
    const found = new Set(corpus.cases.map(({ id }: { id: string }) => id));
    for (const program of probes.programs) {
      found.add(`api/${program.id}`);
    }
    for (const id of selected) {
      if (!found.has(id) && !id.startsWith("console/")) {
        throw Error(`No eligible JavaScript case matches ${id}`);
      }
    }
  }
  const references = prepareReference(root, { builtins, engine262 }, requireCommand);
  const documents = corpus.cases.filter(
    (item: ScriptCase) => item.htmlDDA || item.canBlock === false
  );
  if (documents.length) {
    references.documentHost = JSON.parse(
      requireCommand(
        process.execPath,
        [path.join(import.meta.dirname, "document-host.ts")],
        JSON.stringify({ cases: documents, harness: corpus.harness })
      )
    );
  }
  freezeWorker(
    root,
    path.join(import.meta.dirname, "../conformance/execute.ts"),
    worker
  );
  freezeWorker(
    root,
    path.join(import.meta.dirname, "../portable.ts"),
    libraryWorker,
    true
  );
  const apiWorker = freezeApiWorker(root, scratch);
  const time = timeProvider(root, requireCommand);
  const zones = zoneFingerprint();
  if (env.TZDIR && zoneFingerprint(env.TZDIR) !== zones) {
    throw Error("Web and system time zone databases differ");
  }
  const buildRuntime = freezeNativeRuntime(
    root,
    scratch,
    requireCommand,
    path.join(frozenRoot, "src"),
    ["modules/host/services.c", ...time.sources]
  );
  const engine = freezeWebEngine(
    root,
    scratch,
    compiler,
    (name, args) => requireCommand(name, args, undefined, 600000),
    time.web
  );
  const reader = freezeImageReader(root, scratch, requireCommand);
  const baseline = stagedHashes(captured);
  function verifyInputs(name: string, phase: string, afterExecution = false) {
    if (zoneFingerprint() !== zones) {
      throw Error(`JavaScript time zone data changed ${phase}. Rerun measurement.`);
    }
    tools.verifyCompiler();
    imports.verify();
    const live = ([file]: string[]) =>
      !compilerOnly(file) && (!afterExecution || liveInput(file, frozenInput));
    const before = baseline.filter(live);
    const current = stagedHashes(capture(name)).filter(live);
    if (afterExecution) {
      requireCommand("python3", [
        "-B",
        path.join(import.meta.dirname, "verify_capture.py"),
        path.join(scratch, "javascript-inputs-before.json"),
        path.join(scratch, name)
      ]);
    }
    if (isDeepStrictEqual(before, current)) {
      return;
    }
    const beforeHashes = Object.fromEntries(before);
    const afterHashes = Object.fromEntries(current);
    const changed = [
      ...new Set([...Object.keys(beforeHashes), ...Object.keys(afterHashes)])
    ].filter((file) => beforeHashes[file] !== afterHashes[file]);
    throw Error(
      `JavaScript inputs changed ${phase} (${changed.join(", ") || "input order or multiplicity changed"}). Rerun measurement.`
    );
  }
  // The compiler, Web engine and preprocessed native units are now frozen.
  // Check checkout drift before spending time compiling those private units.
  verifyInputs(
    "javascript-inputs-after.json",
    "while freezing compiler/runtime artifacts"
  );
  const artifacts = {
    compiler,
    runner,
    "zx-html.so": html,
    ...(needsTransport ? { "libzx-webtransport.so": transport } : {}),
    "zx-modules.so": modules,
    worker,
    library_worker: libraryWorker,
    api_worker: apiWorker,
    reference: builtins,
    engine262,
    image_reader: reader,
    web_worker: engine.worker,
    web_module: engine.module,
    web_wasm: engine.wasm,
    native_runtime: buildRuntime()
  };
  // The browser reference can take several minutes. Run it after the
  // compiler is frozen, then check all still-live inputs before Test262.
  const library = probes.programs.length
    ? prepareLibrary(
        path.join(scratch, "javascript-api"),
        env,
        references.node,
        reference.sources[1].version,
        probes
      )
    : undefined;
  if (library) {
    verifyInputs("javascript-inputs-library.json", "during API reference checks", true);
  }
  const fingerprint = () => ({
    ...Object.fromEntries(
      Object.entries(artifacts).map(([name, file]) => [
        name,
        hash(fs.readFileSync(file))
      ])
    ),
    ...(library
      ? {
          library_programs: hash(library.evidence())
        }
      : {}),
    native_headers: hash(
      JSON.stringify(
        headers.map((item: { path: string }) => [
          item.path,
          hash(fs.readFileSync(path.join(frozenRoot, item.path)))
        ])
      )
    )
  });
  const frozen = fingerprint();
  // Share only immutable inputs. Keep corpus order stable irrespective of the
  // order in which compilers and reference processes finish.
  const results: (Result & { feature: string })[] = new Array(corpus.cases.length);
  let completed = 0;
  let failed = 0;
  let unresolved = 0;
  const count = Math.min(jobs, corpus.cases.length);
  const workers: Worker[] = [];
  const captureHash = hash(JSON.stringify(captured));
  let loaded = false;
  // The first result of the last worker proves that every module was loaded.
  // Check all live inputs once more there, then only those still read later.
  function checkInputs() {
    checkTest262Inputs(
      root,
      staged,
      (file) => (loaded && !lateInput(file)) || frozenInput(file)
    );
  }
  const started = new Set<number>();
  if (!count) {
    checkInputs();
    loaded = true;
  }
  const log = test262Log(env.ZIRAN_TEST262_LOG, {
    seed,
    selected: results.length,
    capture_sha256: captureHash,
    artifacts: frozen
  });
  // Each case writes some 16 MB that the next case replaces, which wears out a drive.
  const memory = env.ZIRAN_COVERAGE_CASES;
  const cases = memory
    ? fs.mkdtempSync(path.join(fs.realpathSync.native(memory), "ziran-cases-"))
    : scratch;
  const runs = Array.from(
    { length: count },
    (_, index) =>
      new Promise<void>((resolve, reject) => {
        const directory = fs.mkdtempSync(path.join(cases, `cases-${index}-`));
        const task = new Worker(new URL("./cases.ts", import.meta.url), {
          env: executionEnv,
          workerData: {
            root,
            sourceRoot: imports.sdk,
            reader,
            scratch,
            directory,
            compiler,
            runner,
            worker,
            libraryWorker,
            engine,
            references,
            prepareServices: time.register,
            includeDirectory: path.join(frozenRoot, "src"),
            harness: corpus.harness,
            cases: corpus.cases.filter((_: unknown, i: number) => i % count === index)
          }
        });
        workers.push(task);
        let next = index;
        task.on("message", (result: Result) => {
          if (result.id !== corpus.cases[next]?.id) {
            reject(Error(`Unexpected JavaScript result: ${result.id}`));
            return;
          }
          const checkpoint = ++completed % 250 === 0 || completed === results.length;
          try {
            log?.record(next, result);
            if (checkpoint) {
              checkInputs();
            }
            if (!loaded && started.add(index).size === count) {
              checkInputs();
              loaded = true;
            }
          } catch (error) {
            reject(error);
            return;
          }
          results[next] = { ...result, feature: result.id };
          next += count;
          failed += Number(result.status === "fail");
          unresolved += Number(result.status === "unresolved");
          if (checkpoint) {
            process.stderr.write(
              `Test262 ${completed}/${results.length} (${failed} failed, ${unresolved} unresolved)\n`
            );
          }
        });
        task.once("error", reject);
        task.once("exit", (code) => {
          if (code !== 0 || next < results.length) {
            reject(Error(`JavaScript worker ${index} exited early (${code})`));
          } else {
            resolve();
          }
        });
      })
  );
  try {
    await Promise.all(runs);
  } finally {
    try {
      await Promise.all(workers.map((task) => task.terminate()));
    } finally {
      log?.close();
      if (memory) {
        fs.rmSync(cases, { recursive: true, force: true });
      }
    }
  }
  if (library) {
    results.push(
      ...(await runLibrary(
        {
          root,
          directory: scratch,
          program: apiWorker,
          compiler,
          runner,
          reader,
          worker: libraryWorker,
          engine,
          prepareServices: time.register
        },
        executionEnv,
        probes,
        library,
        path.join(frozenRoot, "src")
      ))
    );
  }
  if (!only || only.some((id) => id.startsWith("console/"))) {
    const fixed = consoleCases("js", scratch, env, compiler, runner, imports.sdk);
    results.push(...fixed.filter(({ id }) => !selected || selected.has(id)));
  }
  if (selected && results.length !== selected.size) {
    throw Error("Unknown JavaScript console case");
  }
  if (!isDeepStrictEqual(frozen, fingerprint())) {
    throw Error("Frozen JavaScript artifacts changed during measurement");
  }
  imports.verify();
  if (zoneFingerprint() !== zones) {
    throw Error(
      "JavaScript time zone data changed during measurement. Rerun measurement."
    );
  }
  checkInputs();
  return Object.assign(results, {
    measurement: {
      frozen_imports_sha256: imports.sha256,
      capture: captured,
      zoneinfo_sha256: zones,
      capture_sha256: captureHash,
      artifacts: frozen,
      validated_before_and_after_freeze: true,
      artifacts_stable: true,
      imports_stable: true
    }
  });
}
