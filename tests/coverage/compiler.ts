// Test bridge to the production C compiler; no source compilation happens here.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { decode, encode, type ZxProgram } from "../../src/zx/format.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

function run(args: string[], input?: Uint8Array): Buffer {
  const result = spawnSync(path.join(root, "build/ziran-compile"), args, {
    cwd: root,
    input,
    maxBuffer: 64 * 1024 * 1024
  });
  if (result.error) {
    throw result.error;
  }
  if (result.status !== 0) {
    throw Error(result.stderr.toString() || "C compiler failed");
  }
  return result.stdout;
}

export function buildCompiler() {
  const result = spawnSync("make", ["-s", "build/ziran-compile"], {
    cwd: root,
    encoding: "utf8"
  });
  if (result.error) {
    throw result.error;
  }
  if (result.status !== 0) {
    throw Error(result.stderr || "cannot build C compiler");
  }
}

export function compileImage(source: string): Buffer {
  return run(["source", source]);
}

export function compile(source: string): ZxProgram {
  return decode(compileImage(source));
}

export function buildNativeImage(image: string, output: string) {
  run(["build", image, "--target", "native", "-o", output]);
}

export function buildNative(program: ZxProgram, output: string) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-native-"));
  try {
    const image = path.join(directory, "app.zx");
    fs.writeFileSync(image, encode(program));
    buildNativeImage(image, output);
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
}
