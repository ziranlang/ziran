import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";

// Pages are built throughout the run, long after the compiler was frozen.
// Use the measured SDK imports and stage the builder and its runtime beside
// them. Dereference ZX source links so later edits cannot affect a page.
export function freezePageInputs(
  root: string,
  directory: string,
  sdk: string,
  inputs: { path: string; sha256: string }[]
) {
  const pageRoot = path.join(directory, "page-sdk");
  fs.mkdirSync(pageRoot);
  fs.symlinkSync(
    path.join(root, "node_modules"),
    path.join(pageRoot, "node_modules"),
    "dir"
  );
  const pageInputs = inputs.filter(
    ({ path: file }) =>
      file.startsWith("src/zx/") ||
      file.startsWith("src/platform/web/") ||
      file.startsWith("tools/web/") ||
      file.startsWith("modules/") ||
      /^src\/[^/]+\.h$/.test(file) ||
      [
        "package.json",
        "package-lock.json",
        "src/pcre2.c",
        "src/platform/window.h",
        "src/platform/image.h",
        "src/platform/image_file.h",
        "src/platform/posix/image.h",
        "tools/apps/service/apps/web.ts",
        "tests/coverage/python/providers.c",
        "tests/coverage/web-engine.ts",
        "tests/zx-image/web_browser.mjs"
      ].includes(file)
  );
  for (const { path: file } of pageInputs) {
    const target = path.join(pageRoot, file);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    if (file.startsWith("modules/")) {
      // Native sources must resolve inside the page module directory.
      // Share the measured bytes without linking back to the live checkout.
      fs.linkSync(path.join(sdk, file), target);
    } else {
      fs.copyFileSync(path.join(root, file), target);
    }
  }
  verifyPageInputs(pageRoot, pageInputs);
  return { pageRoot, pageInputs };
}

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

// Large imports can take longer to optimize than to execute. The native
// linker compiles the app, bindings and library modules separately.
export function commandTimeout(command: string, args: string[], directory: string) {
  const buildingSdk = command === "make" || (command === "sh" && args[1] === "make");
  const compilingUnit =
    command === "clang" &&
    args.includes("-c") &&
    args.some(
      (arg) =>
        arg.endsWith(".ll") && path.dirname(arg) === path.join(directory, "units")
    );
  return buildingSdk || compilingUnit ? 600000 : 120000;
}

/** Run a command and return its output. DIRECTORY holds the program being compiled. */
export function commands(root: string, directory: string, env: NodeJS.ProcessEnv) {
  return function run(command: string, args: string[], input?: string) {
    const timeout = commandTimeout(command, args, directory);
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
