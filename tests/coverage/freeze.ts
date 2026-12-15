import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { isDeepStrictEqual } from "node:util";
import { buildSync } from "esbuild";
import { readerSetup } from "../../src/zx/reader.ts";
import { freezeNativeRuntime, nativeLinker } from "./native.ts";

type Run = (command: string, args: string[]) => string;
const hash = (data: Buffer | string) => createHash("sha256").update(data).digest("hex");
const digest = (file: string) => hash(fs.readFileSync(file));

// Include the verifier in the worker digest. A later compiler rebuild must not
// change how a frozen suite decodes its images or require Make in a child.
export function freezeWorker(root: string, entry: string, outfile: string) {
  buildSync({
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

// Use the same compiler, portable runner and native headers for every example,
// even when another build updates the checkout during the comparisons.
export function freeze(
  suite: "java" | "python" | "raylib" | "raygui" | "direct2d" | "typescript",
  root: string,
  dir: string,
  run: Run
) {
  function capture() {
    const file = path.join(dir, "inputs.json");
    run("python3", ["scripts/site_coverage.py", "capture", suite, "--output", file]);
    return JSON.parse(fs.readFileSync(file, "utf8")) as {
      inputs: { path: string; sha256: string }[];
    };
  }
  const before = capture();
  // The runner loads service providers relative to its own executable. Keep
  // the HTTP provider declared by the Python requests module with this copy.
  const providers = suite === "python" ? ["zx-http.so"] : [];
  const make = providers.length
    ? ["sh", path.join(root, "tools/native-env"), "make"]
    : ["make"];
  run(make[0], [
    ...make.slice(1),
    "-s",
    "-j1",
    "build/ziran-compile",
    "build/ziran-run",
    ...providers.map((file) => `build/${file}`)
  ]);
  for (const file of providers) {
    fs.copyFileSync(path.join(root, "build", file), path.join(dir, file));
  }
  const compiler = path.join(dir, "ziran-compile");
  const runner = path.join(dir, "ziran-run");
  const worker = path.join(dir, "portable.mjs");
  fs.copyFileSync(path.join(root, "build/ziran-compile"), compiler);
  fs.copyFileSync(path.join(root, "build/ziran-run"), runner);
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
  const headers = before.inputs.filter(
    (item) => item.path.startsWith("src/") && /\.(h|inc|def)$/.test(item.path)
  );
  const include = path.join(dir, "include");
  for (const item of headers) {
    const file = path.join(include, item.path);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.copyFileSync(path.join(root, item.path), file);
    if (digest(file) !== item.sha256) {
      throw Error(`Header changed while freezing: ${item.path}`);
    }
  }
  const includes = path.join(include, "src");
  const buildRuntime = freezeNativeRuntime(root, dir, run, includes);
  const hashes = (snapshot: typeof before) =>
    snapshot.inputs.map((item) => [item.path, item.sha256]);
  if (!isDeepStrictEqual(hashes(before), hashes(capture()))) {
    throw Error(
      `${suite} inputs changed while freezing the compiler and runtimes. Rerun measurement.`
    );
  }
  const runtime = buildRuntime();
  const native = nativeLinker(dir, run, compiler, includes, runtime);
  const fingerprint = () => ({
    compiler: digest(compiler),
    runner: digest(runner),
    ...Object.fromEntries(
      providers.map((file) => [file, digest(path.join(dir, file))])
    ),
    worker: digest(worker),
    native_runtime: digest(runtime),
    native_headers: hash(
      JSON.stringify(
        headers.map((item) => [item.path, digest(path.join(include, item.path))])
      )
    )
  });
  const artifacts = fingerprint();
  return {
    capture: before,
    compiler,
    runner,
    worker,
    native,
    finish(reference: string[] | string[][]) {
      if (!isDeepStrictEqual(artifacts, fingerprint())) {
        throw Error(`${suite} execution artifacts changed during measurement`);
      }
      return {
        capture: before,
        capture_sha256: hash(JSON.stringify(before)),
        artifacts: { ...artifacts, reference: hash(JSON.stringify(reference)) },
        validated_before_and_after_freeze: true,
        artifacts_stable: true
      };
    }
  };
}
