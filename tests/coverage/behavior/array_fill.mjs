import { spawnSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { freezeWorker } from "../freeze.ts";
import { nativeCompiler } from "../native.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
const work = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-array-fill-"));
const env = { ...process.env, ZIRAN_ROOT: root, MAKEFLAGS: "-j1" };

function run(command, args) {
  const result = spawnSync(command, args, {
    cwd: root,
    env,
    encoding: "utf8",
    timeout: 300000
  });
  if (result.error || result.status !== 0) {
    throw Error(`${command}: ${result.error ?? result.stderr}`);
  }
  return result.stdout;
}

try {
  run("make", ["-s", "-j1", "build/ziran-compile", "build/ziran-run"]);
  const source = path.join(root, "tests/coverage/behavior/array_fill.ts");
  const reference = path.join(work, "reference.ts");
  const image = path.join(work, "array-fill.zx");
  fs.writeFileSync(
    reference,
    fs
      .readFileSync(source, "utf8")
      .replace('import { print } from "ziran";', "const print = console.log;") +
      "\nmain();\n"
  );
  const expected = run(process.execPath, [reference]);
  fs.writeFileSync(path.join(work, "expected.txt"), expected);
  run(path.join(root, "build/ziran-compile"), [
    "build",
    source,
    "--target",
    "zx",
    "-o",
    image
  ]);
  const worker = path.join(work, "portable.mjs");
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
  const execute = [
    ["interpreter", () => run(path.join(root, "build/ziran-run"), [image])],
    ["portable", () => run(process.execPath, [worker, image])],
    ["native", () => run(nativeCompiler(root, work, run)(image), [])]
  ];
  for (const [backend, output] of execute) {
    const actual = output();
    fs.writeFileSync(path.join(work, backend + ".txt"), actual);
    if (actual !== expected) {
      throw Error(`${backend} differs from Node`);
    }
    console.log(
      `PASS array fill ${backend}: ${expected.trimEnd().split("\n").length} observations`
    );
  }
} catch (error) {
  console.error(`Retained array fill evidence: ${work}`);
  throw error;
}
fs.rmSync(work, { recursive: true });
