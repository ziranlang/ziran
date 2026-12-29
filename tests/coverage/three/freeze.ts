import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { isDeepStrictEqual } from "node:util";
import { nativeCompiler } from "../native.ts";

type Run = (command: string, args: string[], timeout?: number) => string;
const hash = (input: string | Buffer) =>
  createHash("sha256").update(input).digest("hex");
const digest = (p: string) => hash(fs.readFileSync(p));

// Compile all clients against one module, then use the same immutable probe
// image for interpretation and native code generation. A source edit while
// preparing those inputs invalidates the run. Later edits cannot reach it.
export function prepare(root: string, dir: string, run: Run) {
  function capture(name: string) {
    const file = path.join(dir, name);
    run("python3", ["scripts/site_coverage.py", "capture", "three", "--output", file]);
    return JSON.parse(fs.readFileSync(file, "utf8")) as {
      inputs: { path: string; sha256: string }[];
    };
  }
  const before = capture("before.json");
  const include = path.join(dir, "include");
  // src/pcre2.h reaches these two through its own includes, which the capture
  // does not follow.
  const pcre2 = ["ziran/pcre2.h", "src/pcre2.h.generic"].map((name) => {
    const file = `modules/pcre2/${name}`;
    return { path: file, sha256: digest(path.join(root, file)) };
  });
  const headers = before.inputs
    .filter((h) => h.path.startsWith("src/") && /\.(h|inc|def)$/.test(h.path))
    .concat(pcre2);
  for (const h of headers) {
    const copy = path.join(include, h.path);
    fs.mkdirSync(path.dirname(copy), { recursive: true });
    fs.copyFileSync(path.join(root, h.path), copy);
    if (digest(copy) !== h.sha256) {
      throw Error(`Three header changed during capture: ${h.path}`);
    }
  }
  return (source: string, expected: Record<string, unknown>) => {
    const image = path.join(dir, "build", "probe.zx");
    run("./ziran", ["build", source, "--target", "zx", "-o", image]);
    run("make", ["-s", "-j1", "build/ziran-compile", "build/ziran-run"]);
    const compiler = path.join(dir, "ziran-compile"),
      runner = path.join(dir, "ziran-run");
    fs.copyFileSync(path.join(root, "build/ziran-compile"), compiler);
    fs.copyFileSync(path.join(root, "build/ziran-run"), runner);
    const build = nativeCompiler(
      root,
      dir,
      (cmd, args) => run(cmd, args, 900000),
      compiler,
      path.join(include, "src")
    );
    const hashes = (items: typeof before.inputs) =>
      items.map((i) => [i.path, i.sha256]);
    const after = capture("after.json");
    if (!isDeepStrictEqual(hashes(before.inputs), hashes(after.inputs))) {
      const previous = Object.fromEntries(hashes(before.inputs));
      const current = Object.fromEntries(hashes(after.inputs));
      const changed = [
        ...new Set([...Object.keys(previous), ...Object.keys(current)])
      ].filter((key) => previous[key] !== current[key]);
      throw Error(
        `Three inputs changed while preparing the compiled artifacts. Rerun measurement. ${changed.join(", ")}`
      );
    }
    const fingerprint = () => ({
      compiler: digest(compiler),
      runner: digest(runner),
      module: digest(path.join(dir, "build", "three.zx")),
      image: digest(image),
      reference: hash(JSON.stringify(expected)),
      native_runtime: digest(path.join(dir, "runtime.o")),
      native_headers: hash(
        JSON.stringify(headers.map((h) => [h.path, digest(path.join(include, h.path))]))
      )
    });
    const artifacts = fingerprint();
    const zx = run(runner, [image]);
    const native = run(build(image), []);
    if (!isDeepStrictEqual(artifacts, fingerprint())) {
      throw Error("Three measurement artifacts changed during execution");
    }
    // Check the SDK imports and probe sources again after execution. A later
    // unrelated commit can then be distinguished from a changed input.
    for (const item of before.inputs) {
      if (
        (item.path.startsWith("modules/") ||
          item.path.startsWith("node_modules/") ||
          item.path.startsWith("tests/coverage/three/")) &&
        digest(path.join(root, item.path)) !== item.sha256
      ) {
        throw Error(`Three import changed during execution: ${item.path}`);
      }
    }
    return {
      zx,
      native,
      measurement: {
        capture: before,
        capture_sha256: hash(JSON.stringify(before)),
        artifacts,
        validated_before_and_after_freeze: true,
        imports_stable: true,
        artifacts_stable: true
      }
    };
  };
}
