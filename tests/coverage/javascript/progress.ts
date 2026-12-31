import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";

// Keep compiler dependencies in the original capture. Once Make and the
// staged imports have been verified, compare just the modules still used by
// other targets. Classify each capture independently so a new runtime edge
// to a previously compiler-only module is always detected.
export function stagedHashes(snapshot: {
  inputs: { path: string; sha256: string }[];
  compiler_modules: string[];
}) {
  const built = new Set(snapshot.compiler_modules);
  return snapshot.inputs
    .filter((item) => !item.path.startsWith("modules/") || !built.has(item.path))
    .map((item) => [item.path, item.sha256]);
}

// After the freeze, execution uses the preprocessed native runtime, copied
// headers and CSS/DOM providers. Build and capture tools are checked again
// by the site against the recorded Git revision. The before/after capture
// still compares every live input and the full contents of frozen artifacts.
export function liveInput(file: string, frozenInput?: (file: string) => boolean) {
  if (
    frozenInput?.(file) ||
    file === "Makefile" ||
    file === "scripts/site_coverage.py" ||
    /^src\/(?:ui\/html\/dom\w*|ui\/css\/\w+|zx\/\w+)\.[ch]$/.test(file)
  ) {
    return false;
  }
  return (
    !file.startsWith("src/compiler/") ||
    file.startsWith("src/compiler/frontends/c99/include/")
  );
}

// Every worker has loaded its modules once it returns a result. From then on
// the run opens only frozen copies, the installed reference packages, system
// headers and the collector that some cases import by path. Other checkout
// files can change without affecting it. Their measured bytes are in the capture.
export function lateInput(file: string) {
  return (
    path.isAbsolute(file) ||
    file.startsWith("node_modules/") ||
    file === "tests/coverage/conformance/collector.c"
  );
}

// Check known paths at progress boundaries without running the preprocessor
// alongside timed cases. The final capture also detects newly added inputs.
export function checkTest262Inputs(
  root: string,
  inputs: { path: string; sha256: string }[],
  frozenInput?: (file: string) => boolean
) {
  const changed = inputs.filter(({ path: name, sha256 }) => {
    if (!liveInput(name, frozenInput)) {
      return false;
    }
    const file = path.resolve(root, name);
    return (
      !fs.existsSync(file) ||
      createHash("sha256").update(fs.readFileSync(file)).digest("hex") !== sha256
    );
  });
  if (changed.length) {
    throw Error(
      `JavaScript inputs changed during Test262 (${changed.map((item) => item.path).join(", ")}). Rerun measurement.`
    );
  }
}

// For diagnosis after an interruption only. The report still requires every
// worker to finish and the final artifact and input checks to pass.
export function test262Log(
  file: string | undefined,
  freeze: {
    seed: number;
    selected: number;
    capture_sha256: string;
    artifacts: Record<string, string>;
  }
) {
  if (!file) {
    return;
  }
  const root = fs.realpathSync(path.resolve(import.meta.dirname, "../../.."));
  const directory = fs.realpathSync(path.dirname(file));
  if (directory === root || directory.startsWith(root + path.sep)) {
    throw Error("Write the Test262 log outside the source checkout");
  }
  const fd = fs.openSync(file, "wx", 0o600);
  try {
    fs.writeFileSync(fd, JSON.stringify({ diagnostic: "Test262", ...freeze }) + "\n");
  } catch (error) {
    fs.closeSync(fd);
    throw error;
  }
  return {
    record(index: number, result: Result) {
      fs.writeFileSync(fd, JSON.stringify({ index, result }) + "\n");
    },
    close() {
      fs.closeSync(fd);
    }
  };
}
