// Test bridge to the production C compiler; no source compilation happens here.
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { decode, type ZxProgram } from "../../src/zx/format.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
export const compilerBuild = path.resolve(root, process.env.BUILD_DIR ?? "build");

function run(args: string[], input?: Uint8Array): Buffer {
  const result = spawnSync(path.join(compilerBuild, "ziran-compile"), args, {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: root },
    input,
    maxBuffer: 256 * 1024 * 1024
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
  const result = spawnSync(
    "make",
    [
      "-s",
      "-j1",
      `BUILD_DIR=${compilerBuild}`,
      path.join(compilerBuild, "ziran-compile")
    ],
    {
      cwd: root,
      encoding: "utf8"
    }
  );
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
