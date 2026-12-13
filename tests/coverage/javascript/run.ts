import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { isDeepStrictEqual } from "node:util";
import { spawnSync } from "node:child_process";
import { buildSync } from "esbuild";
import { nativeCompiler } from "../native.ts";
import { prepareReference, runtimeAdapter } from "../conformance/adapter.ts";

type Inventory = {
  sources: { version: string; sha256: string }[];
  features: { id: string }[];
  excluded: { reason?: string; count?: number }[];
};

export function javascript(
  reference: Inventory,
  scratch: string,
  env: NodeJS.ProcessEnv,
  limit = 256,
  seed = 262
) {
  const root = path.resolve(import.meta.dirname, "../../..");
  // The WebHost resolves the compiler beside the executable for dynamic scripts.
  const compiler = path.join(scratch, "ziran-compile");
  const runner = path.join(scratch, "javascript-run");
  const worker = path.join(scratch, "javascript-execute.mjs");
  const builtins = path.join(scratch, "javascript-reference.js");
  function command(
    executable: string,
    args: string[],
    input?: string,
    timeout = 10000
  ) {
    const result = spawnSync(executable, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root, PYTHONDONTWRITEBYTECODE: "1" },
      input,
      timeout,
      killSignal: "SIGKILL",
      maxBuffer: 4 * 1024 * 1024
    });
    if (result.error) {
      throw result.error;
    }
    if (result.signal) {
      throw Error(`${path.basename(executable)} terminated by ${result.signal}`);
    }
    return result;
  }
  function requireCommand(
    executable: string,
    args: string[],
    input?: string,
    timeout = 120000
  ) {
    const result = command(executable, args, input, timeout);
    if (result.status !== 0) {
      throw Error(
        result.stderr.toString() ||
          result.stdout.toString() ||
          `${executable} exited ${result.status}`
      );
    }
    return result.stdout.toString();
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
  const captured = capture("javascript-inputs-before.json");
  const headers = captured.inputs.filter(
    (item: { path: string }) =>
      item.path.startsWith("src/") && /\.(h|inc|def)$/.test(item.path)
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
      String(seed)
    ],
    undefined,
    360000
  );
  const corpus = JSON.parse(fs.readFileSync(corpusPath, "utf8"));
  if (
    corpus.eligible !== reference.features.length ||
    corpus.cases.length !== Math.min(limit, corpus.eligible) ||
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
  const test262Node = prepareReference(root, builtins, requireCommand);
  requireCommand(
    "make",
    ["-s", "-j1", "build/ziran-compile", "build/ziran-run"],
    undefined,
    600000
  );
  fs.copyFileSync(path.join(root, "build/ziran-compile"), compiler);
  fs.copyFileSync(path.join(root, "build/ziran-run"), runner);
  buildSync({
    entryPoints: [path.join(import.meta.dirname, "../conformance/execute.ts")],
    bundle: true,
    format: "esm",
    platform: "node",
    outfile: worker
  });
  const build = nativeCompiler(
    root,
    scratch,
    requireCommand,
    compiler,
    path.join(frozenRoot, "src")
  );
  const after = capture("javascript-inputs-after.json");
  const hashes = (value: typeof captured) =>
    value.inputs.map((item: { path: string; sha256: string }) => [
      item.path,
      item.sha256
    ]);
  if (!isDeepStrictEqual(hashes(captured), hashes(after))) {
    const beforeHashes = Object.fromEntries(hashes(captured));
    const afterHashes = Object.fromEntries(hashes(after));
    const changed = [
      ...new Set([...Object.keys(beforeHashes), ...Object.keys(afterHashes)])
    ].filter((file) => beforeHashes[file] !== afterHashes[file]);
    throw Error(
      `JavaScript inputs changed while freezing compiler/runtime artifacts (${changed.join(", ")}). Rerun measurement.`
    );
  }
  const artifacts = {
    compiler,
    runner,
    worker,
    reference: builtins,
    native_runtime: path.join(scratch, "runtime.o")
  };
  const fingerprint = () => ({
    ...Object.fromEntries(
      Object.entries(artifacts).map(([name, file]) => [
        name,
        hash(fs.readFileSync(file))
      ])
    ),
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
  const detail = (error: unknown) =>
    (error instanceof Error ? error.message : String(error))
      .replaceAll(scratch, "<case>")
      .replaceAll(root + "/", "")
      .trim()
      .slice(0, 320);
  const compare = runtimeAdapter({
    scratch,
    compiler,
    runner,
    worker,
    test262Node,
    builtins,
    corpus,
    build,
    command,
    requireCommand,
    detail
  });
  const results = corpus.cases.map((item: { id: string; source: string }) => ({
    ...compare(item, true),
    feature: item.id
  }));
  if (!isDeepStrictEqual(frozen, fingerprint())) {
    throw Error("Frozen JavaScript artifacts changed during measurement");
  }
  return Object.assign(results, {
    measurement: {
      capture: captured,
      capture_sha256: hash(JSON.stringify(captured)),
      artifacts: frozen,
      validated_before_and_after_freeze: true,
      artifacts_stable: true
    }
  });
}
