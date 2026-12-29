import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";

// Only omit native sources used exclusively by the preprocessed runtime,
// copied headers and providers. The archive checks their exact Git pins.
export function liveInput(file: string, frozenImport?: (file: string) => boolean) {
  if (frozenImport?.(file) || /^src\/(?:ui\/html\/dom\w*|zx\/\w+)\.[ch]$/.test(file)) {
    return false;
  }
  return (
    !file.startsWith("src/compiler/") ||
    file.startsWith("src/compiler/frontends/c99/include/")
  );
}

// Check known paths at progress boundaries without running the preprocessor
// alongside timed cases. The final capture also detects newly added inputs.
export function checkTest262Inputs(
  root: string,
  inputs: { path: string; sha256: string }[],
  frozenImport?: (file: string) => boolean
) {
  const changed = inputs.filter(({ path: name, sha256 }) => {
    if (!liveInput(name, frozenImport)) {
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
