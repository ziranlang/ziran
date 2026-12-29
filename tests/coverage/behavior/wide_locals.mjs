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
  const fixtures = [
    ["wide_locals.c", 142],
    ["wide_returns.c", 338],
    ["wide_arguments.c", 321],
    ["wide_slots.c", 704]
  ].map(([file, count]) => {
    const source = path.join(import.meta.dirname, file);
    const ref = path.join(work, `${file}.reference`);
    run(path.join(root, "tests/standalone-cc"), [
      "-std=c99",
      "-O2",
      "-DREFERENCE",
      source,
      "-o",
      ref
    ]);
    const expected = run(ref, []);
    assert.equal(expected.trimEnd().split("\n").length, count);
    return [source, expected];
  });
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
  const views = path.join(work, "views.js");
  const reference = path.join(work, "views-reference.mjs");
  const body = `export function main() {
  const all = new Uint32Array(4);
  const words = new Uint32Array(all.buffer, 4, 2);
  all[0] = 91;
  all[3] = 92;
  words[-0] = -3.75;
  words[1] = words[0] + 8;
  words[1] ^= 0x80000000;
  words[2] = 33;
  words[0.5] = 17;
  words["-0"] = 18;
  print(JSON.stringify([all[0], all[1], all[2], all[3], words[2], words[0.5], words["-0"]]));
  for (const number of [NaN, Infinity, -Infinity, 2 ** 63, -(2 ** 63), 2 ** 63 + 4096]) {
    words[1] = number;
    print(words[1]);
  }
  let calls = 0;
  words[0] = { valueOf() { calls++; all.buffer.transfer(); return 3; } };
  words[0] = 55;
  print(JSON.stringify([calls, all.length, words[0], words.length]));
  const buffer = new ArrayBuffer(12, { maxByteLength: 16 });
  const fixed = new Uint32Array(buffer, 4, 2);
  const tracking = new Uint32Array(buffer);
  fixed[0] = 12;
  buffer.resize(8);
  fixed[0] = 19;
  print(JSON.stringify([tracking[1], fixed[0]]));
  buffer.resize(16);
  fixed[1] = 23;
  print(JSON.stringify([tracking[1], tracking[2], fixed[0], fixed[1]]));
  const big = new BigUint64Array(1);
  try { big[0] = 42; } catch (error) { print(error instanceof TypeError); }
  big[0] = 42n;
  print(Number(big[0]));
  const map = new Map();
  map[0] = 42;
  print(map[0]);
  const shared = new SharedArrayBuffer(16);
  const alias = new Uint32Array(shared, 4, 2);
  alias[1] = -2;
  print(new Uint32Array(shared)[2]);
}`;
  fs.writeFileSync(views, `import { print } from "ziran";\n${body}\n`);
  fs.writeFileSync(reference, `const print = console.log;\n${body}\nmain();\n`);
  const worker = path.join(work, "portable.mjs");
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
  const link = nativeCompiler(root, work, run);
  for (const [entry, output] of [
    ...fixtures,
    [views, run(process.execPath, [reference])],
    [objects, "4\n1\n9\n1\n14\n1\n19\n1\n21\n222\n123\n"]
  ]) {
    const image = path.join(work, path.basename(entry) + ".zx");
    run("build/ziran-compile", ["build", entry, "--target", "zx", "-o", image]);
    assert.equal(run("build/ziran-run", [image]), output);
    if (path.basename(entry) === "wide_slots.c") {
      const { functionTable } = JSON.parse(
        run("build/ziran-compile", ["inspect", image, "--details"])
      );
      const parameters = (name) =>
        functionTable.find((f) => f.name === name).parameters;
      for (const name of ["mix", "nested"]) {
        assert.deepEqual(
          parameters(name),
          ["number", "number", "number", "array"],
          name
        );
      }
      assert.deepEqual(parameters("signed_word"), ["number", "number", "array"]);
      assert.deepEqual(parameters("recurse"), Array(3).fill("number"));
      for (const name of ["visible", "escaped", "local", "vol"]) {
        assert.deepEqual(parameters(name), ["object"], name);
      }
      assert.deepEqual(parameters("variadic"), ["object", "object"]);
    }
    if (path.basename(entry) === "wide_arguments.c") {
      const { functionTable } = JSON.parse(
        run("build/ziran-compile", ["inspect", image, "--details"])
      );
      const parameters = (name) =>
        functionTable.find((f) => f.name === name).parameters;
      assert.deepEqual(parameters("fold"), Array(6).fill("number"));
      assert.deepEqual(parameters("recurse"), Array(3).fill("number"));
      for (const name of ["visible", "escaped", "local_pointer", "addressable"]) {
        assert.deepEqual(parameters(name), ["object"], name);
      }
    }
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
  for (const helper of [false, true]) {
    const definition = helper
      ? `static uint64_t make_pair(unsigned i) {
  return ((uint64_t)(i + 1) << 32) | (i ^ 0xffffffffu);
}`
      : "";
    const allocations = [1, 4097].map((trips) => {
      const loop = path.join(work, `loop-${helper}-${trips}.c`);
      const image = `${loop}.zx`;
      const profile = `${loop}.json`;
      fs.writeFileSync(
        loop,
        `#include <stdint.h>
#include <zx.h>
${definition}
int main(void) {
  uint64_t value = 0xfffffffeull;
  for (unsigned i = 0; i < ${trips}; ++i) {
    value += ${helper ? "make_pair(i)" : "0x100000001ull"};
    value ^= 0x9e3779b97f4a7c15ull;
  }
  zxv_print(zx((uint32_t)(value >> 32)));
  zxv_print(zx((uint32_t)value));
  return 0;
}`
      );
      let value = 0xfffffffen;
      for (let i = 0; i < trips; ++i) {
        const addend = helper
          ? (BigInt(i + 1) << 32n) | (BigInt(i) ^ 0xffffffffn)
          : 0x100000001n;
        value = BigInt.asUintN(64, value + addend) ^ 0x9e3779b97f4a7c15n;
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
    console.log(
      "PASS constant allocations at 1 and 4097 iterations",
      helper ? "helper" : "local",
      allocations[0]
    );
  }

  // Packed C storage and direct typed arrays both use numeric GET and SET.
  // Vary the index beyond the small property keys and consume every read.
  const viewAllocations = [1, 4097].map((trips) => {
    const file = path.join(work, `view-${trips}.ts`);
    const image = `${file}.zx`;
    const profile = `${file}.json`;
    fs.writeFileSync(
      file,
      `import { print } from "ziran";
export function main() {
  const words = new Uint32Array(2048);
  let total = 0;
  for (let i = 0; i < ${trips}; ++i) {
    const index = 1024 + (i & 1023);
    words[index] = -1 - i;
    total = (total + words[index]) >>> 0;
  }
  print(total);
}`
    );
    const expected = (-(trips * (trips + 1)) / 2) >>> 0;
    run("build/ziran-compile", ["build", file, "--target", "zx", "-o", image]);
    assert.equal(
      run("build/ziran-run", [image], { ZIRAN_HEAP_PROFILE: profile }),
      `${expected}\n`
    );
    const count = JSON.parse(fs.readFileSync(profile, "utf8")).allocated_objects;
    assert.ok(Number.isSafeInteger(count) && count > 0);
    return count;
  });
  assert.equal(viewAllocations[1], viewAllocations[0]);
  console.log("PASS constant allocations for numeric view indexes", viewAllocations[0]);

  // A private call consumes the words directly even when its result is narrow.
  const argumentAllocations = [1, 4097].map((trips) => {
    const file = path.join(work, `arguments-${trips}.c`);
    const image = `${file}.zx`;
    const profile = `${file}.json`;
    fs.writeFileSync(
      file,
      `#include <stdint.h>
#include <zx.h>
static uint32_t mix(uint64_t x, unsigned n, uint64_t y) {
  x += y;
  return (uint32_t)(x >> 32) ^ (uint32_t)x ^ n;
}
int main(void) {
  uint32_t sum = 0;
  uint64_t x = 0xffffffffull;
  for (unsigned i = 0; i < ${trips}; ++i) {
    sum ^= mix(x, i, 0x100000001ull + i);
    x += 0x800000001ull;
  }
  zxv_print(zx(sum));
  return 0;
}`
    );
    let sum = 0n;
    for (let i = 0n; i < BigInt(trips); ++i) {
      const word = 0x200000000n + 0x800000002n * i;
      sum ^= (word >> 32n) ^ (word & 0xffffffffn) ^ i;
    }
    run("build/ziran-compile", ["build", file, "--target", "zx", "-o", image]);
    assert.equal(
      run("build/ziran-run", [image], { ZIRAN_HEAP_PROFILE: profile }),
      `${sum}\n`
    );
    const count = JSON.parse(fs.readFileSync(profile, "utf8")).allocated_objects;
    assert.ok(Number.isSafeInteger(count) && count > 0);
    return count;
  });
  assert.equal(argumentAllocations[0], argumentAllocations[1]);
  console.log(
    "PASS constant allocations for private wide arguments",
    argumentAllocations[1]
  );

  // A non-inlined helper must snapshot its high word before a sibling call.
  // Keep both printed words distinct so string interning is constant.
  const resultAllocations = [1, 4097].map((trips) => {
    const file = path.join(work, `results-${trips}.c`);
    const image = `${file}.zx`;
    const profile = `${file}.json`;
    fs.writeFileSync(
      file,
      `#include <stdint.h>
#include <zx.h>
static uint64_t add(uint64_t x) {
  return x + 0x100000001ull;
}
int main(void) {
  uint64_t x = 0xffffffffull;
  for (unsigned i = 0; i < ${trips}; ++i) {
    x = add(add(x)) + add(~(uint64_t)i);
  }
  zxv_print(zx((uint32_t)(x >> 32)));
  zxv_print(zx((uint32_t)x));
  return 0;
}`
    );
    let x = 0xffffffffn;
    const add = (word) => BigInt.asUintN(64, word + 0x100000001n);
    for (let i = 0; i < trips; ++i) {
      x = BigInt.asUintN(64, add(add(x)) + add(~BigInt(i)));
    }
    assert.notEqual(x >> 32n, x & 0xffffffffn);
    run("build/ziran-compile", ["build", file, "--target", "zx", "-o", image]);
    assert.equal(
      run("build/ziran-run", [image], { ZIRAN_HEAP_PROFILE: profile }),
      `${x >> 32n}\n${x & 0xffffffffn}\n`
    );
    const count = JSON.parse(fs.readFileSync(profile, "utf8")).allocated_objects;
    assert.ok(Number.isSafeInteger(count) && count > 0);
    return count;
  });
  assert.equal(resultAllocations[0], resultAllocations[1]);
  console.log(
    "PASS constant allocations for private wide results",
    resultAllocations[0]
  );

  // A large caller must keep all of its calls, including the first few sites.
  const sites = 80;
  const large = path.join(work, "many-calls.c");
  fs.writeFileSync(
    large,
    `#include <stdint.h>
#include <zx.h>
static uint64_t make_pair(unsigned i) {
  return ((uint64_t)(i + 1) << 32) | (i ^ 0xffffffffu);
}
int main(void) {
  unsigned i = 0;
  uint64_t sum = 0;
  ${"sum += make_pair(i++);\n  ".repeat(sites)}
  zxv_print(zx(i));
  zxv_print(zx((uint32_t)(sum >> 32)));
  zxv_print(zx((uint32_t)sum));
  return 0;
}`
  );
  let sum = 0n;
  for (let i = 0n; i < BigInt(sites); ++i) {
    sum += ((i + 1n) << 32n) | (i ^ 0xffffffffn);
  }
  const profile = `${large}.tsv`;
  run("build/ziran-compile", ["build", large, "--target", "zx", "-o", `${large}.zx`]);
  assert.equal(
    run("build/ziran-run", [`${large}.zx`], { ZIRAN_EXECUTION_PROFILE: profile }),
    `${sites}\n${sum >> 32n}\n${sum & 0xffffffffn}\n`
  );
  const entries = fs.readFileSync(profile, "utf8").trim().split("\n").slice(1);
  const helpers = entries.filter((line) => {
    const [id, interpreted, compiled] = line.split("\t");
    return id !== "loaded" && Number(interpreted) + Number(compiled) === sites;
  });
  assert.equal(helpers.length, 1, entries.join("\n"));
  console.log("PASS whole-caller growth budget", sites, "helper calls");
} catch (error) {
  console.error(`Retained evidence in ${work}`);
  throw error;
}
fs.rmSync(work, { recursive: true });
