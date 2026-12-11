import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { compileImage, buildNativeImage, buildCompiler } from "../compiler.ts";
import { cases } from "./cases.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  detail?: string;
  backends: Record<string, string>;
};

export function c(): Result[] {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-c99-coverage-"));
  const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
  for (const name of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[name];
  }
  function command(executable: string, args: string[]) {
    const result = spawnSync(executable, args, {
      cwd: directory,
      env,
      encoding: "utf8",
      timeout: 60000,
      maxBuffer: 4 * 1024 * 1024
    });
    if (result.error) {
      throw result.error;
    }
    return {
      ok: result.status === 0,
      stdout: result.stdout,
      stderr: result.stderr || result.signal || ""
    };
  }
  try {
    buildCompiler();
    const built = command("make", ["-C", root, "-j1", "build/ziran-run"]);
    if (!built.ok) {
      throw Error(built.stderr);
    }
    // Fixtures rely on assert: each backend must reach main and propagate failure.
    const canarySource = path.join(directory, "assert-canary.c");
    fs.writeFileSync(
      canarySource,
      "#include <assert.h>\nint main(void) { assert(0); return 0; }\n"
    );
    const canaryBytes = compileImage(canarySource);
    const canaryImage = path.join(directory, "assert-canary.zx");
    fs.writeFileSync(canaryImage, canaryBytes);
    if (command(path.join(root, "build/ziran-run"), [canaryImage]).ok) {
      throw Error("C ZX backend ignored the assertion canary");
    }
    const portableScript = fileURLToPath(new URL("./portable.ts", import.meta.url));
    const portableCanary = command(process.execPath, [portableScript, canaryImage]);
    if (portableCanary.ok || !portableCanary.stderr.includes("assertion failed")) {
      throw Error(
        "Portable ZX backend did not propagate the assertion canary: " +
          portableCanary.stderr
      );
    }
    const canaryNative = path.join(directory, "assert-canary-native");
    buildNativeImage(canaryImage, canaryNative);
    if (command(canaryNative, []).ok) {
      throw Error("Native ZX backend ignored the assertion canary");
    }
    const compiler = process.env.CC || "cc";
    const results: Result[] = [];
    for (const test of cases) {
      const source = path.join(directory, test.id + ".c");
      fs.writeFileSync(source, test.source);
      const oracle = path.join(directory, test.id + "-oracle");
      const checked = command(compiler, [
        "-std=c99",
        "-pedantic-errors",
        "-O0",
        source,
        "-lm",
        "-o",
        oracle
      ]);
      if (!checked.ok) {
        throw Error(`Invalid C99 oracle fixture ${test.id}: ${checked.stderr}`);
      }
      const expected = command(oracle, []);
      if (!expected.ok) {
        throw Error(`Invalid C99 expectation ${test.id}: ${expected.stderr}`);
      }
      const result: Result = {
        id: test.id,
        feature: test.feature,
        status: "fail",
        backends: {}
      };
      let bytes: Buffer;
      try {
        bytes = compileImage(source);
      } catch (error) {
        result.backends.compile = "fail";
        result.detail = String(error)
          .replaceAll(directory + "/", "")
          .trim();
        results.push(result);
        continue;
      }
      const image = path.join(directory, test.id + ".zx");
      fs.writeFileSync(image, bytes);
      const details: string[] = [];
      const interpreted = command(path.join(root, "build/ziran-run"), [image]);
      result.backends.zx =
        interpreted.ok && interpreted.stdout === expected.stdout ? "pass" : "fail";
      if (result.backends.zx === "fail") {
        details.push(`zx: ${interpreted.stderr || "output mismatch"}`);
      }
      try {
        const observed = command(process.execPath, [portableScript, image]);
        result.backends.portable =
          observed.ok && observed.stdout === expected.stdout ? "pass" : "fail";
        if (result.backends.portable === "fail") {
          details.push(`portable: ${observed.stderr || "output mismatch"}`);
        }
      } catch (error) {
        result.backends.portable = "fail";
        details.push(`portable: ${error}`);
      }
      const executable = path.join(directory, test.id + "-native");
      try {
        buildNativeImage(image, executable);
        const native = command(executable, []);
        result.backends.native =
          native.ok && native.stdout === expected.stdout ? "pass" : "fail";
        if (result.backends.native === "fail") {
          details.push(`native: ${native.stderr || "output mismatch"}`);
        }
      } catch (error) {
        result.backends.native = "fail";
        details.push(`native: ${error}`);
      }
      result.status = details.length ? "fail" : "pass";
      if (details.length) {
        result.detail = details.join("; ").replaceAll(directory + "/", "");
      }
      results.push(result);
    }
    return results;
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
}
