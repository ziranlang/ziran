import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freezeWorker } from "../freeze.ts";
import { nativeCompiler } from "../native.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const work = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-wide-locals-"));
const env = { ...process.env, ZIRAN_ROOT: root, MAKEFLAGS: "-j1" };
const run = (file, args, extraEnv = {}) =>
  execFileSync(file, args, {
    cwd: root,
    env: { ...env, ...extraEnv },
    encoding: "utf8",
    timeout: 180000
  });
try {
  run("make", ["-s", "-j1", "build/ziran-compile", "build/ziran-run"]);
  const source = path.join(import.meta.dirname, "wide_locals.c");
  const ref = path.join(work, "reference");
  run(process.env.CC || "cc", ["-std=c99", "-O2", "-DREFERENCE", source, "-o", ref]);
  const expected = run(ref, []);
  assert.equal(expected.trimEnd().split("\n").length, 132);
  const objects = path.join(work, "objects.ts");
  fs.writeFileSync(
    objects,
    `import { print } from "ziran";
let calls = 0;
function count(): number { calls += 1; return calls; }
function combine(item: { value: number }, extra: number) { return item.value + extra; }
export function main() {
  const kept = { value: count() };
  for (let i = 0; i < 8; ++i) {
    ({ unused: count(), next: count() });
    const item = i % 2 ? kept : { value: count() };
    print(item.value);
  }
  print(calls);
  // The first argument is live across both arms of the second argument.
  for (let i = 0; i < 2; ++i) {
    print(combine({ value: count() }, i ? 100 : 200));
  }
}`
  );
  const worker = path.join(work, "portable.mjs");
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
  const link = nativeCompiler(root, work, run);
  for (const [entry, output] of [
    [source, expected],
    [objects, "4\n1\n9\n1\n14\n1\n19\n1\n21\n222\n123\n"]
  ]) {
    const image = path.join(work, path.basename(entry) + ".zx");
    run("build/ziran-compile", ["build", entry, "--target", "zx", "-o", image]);
    assert.equal(run("build/ziran-run", [image]), output);
    assert.equal(run(process.execPath, [worker, image]), output);
    assert.equal(run(link(image), []), output);
    console.log(
      "PASS",
      path.basename(entry),
      output.trimEnd().split("\n").length,
      "observations on interpreter, portable and native"
    );
  }

  // Changing only the trip count must not create more integer objects.
  const allocations = [1, 4097].map((trips) => {
    const loop = path.join(work, `loop-${trips}.c`);
    const image = `${loop}.zx`;
    const profile = `${loop}.json`;
    fs.writeFileSync(
      loop,
      `#include <stdint.h>
#include <zx.h>
int main(void) {
  uint64_t value = 0xfffffffeull;
  for (unsigned i = 0; i < ${trips}; ++i) {
    value += 0x100000001ull;
    value ^= 0x9e3779b97f4a7c15ull;
  }
  zxv_print(zx((uint32_t)(value >> 32)));
  zxv_print(zx((uint32_t)value));
  return 0;
}`
    );
    let value = 0xfffffffen;
    for (let i = 0; i < trips; ++i) {
      value = BigInt.asUintN(64, value + 0x100000001n) ^ 0x9e3779b97f4a7c15n;
    }
    run("build/ziran-compile", ["build", loop, "--target", "zx", "-o", image]);
    assert.equal(
      run("build/ziran-run", [image], { ZIRAN_HEAP_PROFILE: profile }),
      `${value >> 32n}\n${value & 0xffffffffn}\n`
    );
    const count = JSON.parse(fs.readFileSync(profile, "utf8")).allocated_objects;
    assert.ok(Number.isSafeInteger(count) && count > 0);
    return count;
  });
  assert.equal(allocations[1], allocations[0]);
  console.log("PASS constant allocations at 1 and 4097 iterations", allocations[0]);
} catch (error) {
  console.error(`Retained evidence in ${work}`);
  throw error;
}
fs.rmSync(work, { recursive: true });
