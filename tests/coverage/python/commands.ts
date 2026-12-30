import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";

// Unlike the frozen native executable, each Chromium page is built from the
// checkout. Hash file contents, including the targets of ZX runtime symlinks.
export function verifyPageInputs(
  root: string,
  inputs: { path: string; sha256: string }[]
) {
  for (const input of inputs) {
    const bytes = fs.readFileSync(path.join(root, input.path));
    if (createHash("sha256").update(bytes).digest("hex") !== input.sha256) {
      throw Error(`Python web build input changed: ${input.path}. Rerun measurement.`);
    }
  }
}

/** Run a command and return its output. DIRECTORY holds the program being compiled. */
export function commands(root: string, directory: string, env: NodeJS.ProcessEnv) {
  return function run(command: string, args: string[], input?: string) {
    // A small import can pull a whole library into the native translation
    // unit. Allow time for optimization without extending program execution.
    const buildingSdk = command === "make" || (command === "sh" && args[1] === "make");
    const timeout =
      buildingSdk || args.includes(path.join(directory, "program.ll"))
        ? 600000
        : 120000;
    // Isolate both file I/O and Tcl profile lookup for each interpreter run.
    const cwd =
      input === undefined ? root : fs.mkdtempSync(path.join(directory, "run-"));
    const gui =
      input !== undefined && command === path.join(root, "tools/private-display");
    const result = spawnSync(command, args, {
      env: gui ? { ...env, HOME: cwd } : env,
      cwd,
      input,
      encoding: "utf8",
      timeout
    });
    if (result.error && "code" in result.error && result.error.code === "ETIMEDOUT") {
      // One slow program is one failed case. It must not end the whole suite.
      throw Error(`${path.basename(command)} did not finish in ${timeout / 1000} s`);
    }
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(
        result.stderr ||
          `${path.basename(command)} exited with ${result.signal ?? result.status}`
      );
    }
    // Only program runs supply stdin (including the empty string). Compare the
    // two streams independently, still rejecting an empty reference stdout.
    return input !== undefined && result.stdout
      ? JSON.stringify([result.stdout, result.stderr])
      : result.stdout;
  };
}

// Keep comparisons byte-for-byte. Only the published diagnostic excerpt loses
// private directory names and a high surrogate cut off at the length limit.
export function failureDetail(
  error: unknown,
  directory: string,
  scratch: string,
  root: string
) {
  let text = String(error);
  for (const prefix of [directory, scratch, root]) {
    text = text
      .replaceAll(prefix + path.sep, "")
      .replaceAll(fs.realpathSync(prefix) + path.sep, "");
  }
  return text.slice(0, 360).replace(/[\uD800-\uDBFF]$/, "");
}
