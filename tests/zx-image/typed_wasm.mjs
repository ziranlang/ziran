// Compile verified functions on the native host, then load the actual Wasm in V8.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-typed-"));
try {
  const executable = path.join(work, "typed");
  const image = path.join(work, "memory.zx");
  execFileSync(process.env.CC || "cc", [
    "-std=gnu11",
    "-O2",
    "-Isrc",
    "tests/zx-image/typed_wasm.c",
    "src/zx/wasm/typed_module.c",
    "src/zx/context.c",
    "build/libzx.a",
    "-lm",
    "-o",
    executable
  ]);
  execFileSync(
    "build/ziran-compile",
    ["build", "tests/zx-image/live_code/memory.c", "-o", image],
    { env: { ...process.env, ZIRAN_ROOT: process.cwd() } }
  );
  const env = { PATH: "", HOME: work };
  const memory = new WebAssembly.Memory({ initial: 1 });
  let base = 80;
  let arenaSize = 128;
  let globalBase = 4;
  const helpers = {
    memory,
    zx_global_bits(module, slot) {
      assert.equal(module, 0);
      assert.equal(slot, 0);
      return BigInt(globalBase);
    },
    zx_ir_memory(op, at, value, count) {
      assert.equal(at, globalBase + 9600);
      assert.equal(count, 5000);
      assert(at + count <= arenaSize);
      assert.equal(value, 1);
      new Uint8Array(memory.buffer, base + at, count).fill(value);
      return at;
    },
    zx_memory_base: () => base,
    zx_memory_size: () => arenaSize,
    zx_wasm_memory_check(address, width, line, id) {
      if ((address >>> 0) + width > arenaSize) {
        throw Error(`bounds ${width} line ${line} function ${id}`);
      }
    },
    zx_ir_typed_trap(code, line, id) {
      throw Error(`trap ${code} line ${line} function ${id}`);
    },
    zx_ir_missing_return() {
      throw Error("missing return");
    }
  };
  function compile(name) {
    const bytes = execFileSync(executable, [image, name], { env });
    assert.deepEqual(bytes, execFileSync(executable, [image, name], { env }));
    const module = new WebAssembly.Module(bytes);
    for (const entry of WebAssembly.Module.imports(module)) {
      assert.equal(entry.kind, entry.name === "memory" ? "memory" : "function");
      assert.equal(entry.module, "zx.typed.v1");
    }
    assert.throws(() => new WebAssembly.Instance(module, {}));
    return new WebAssembly.Instance(module, { "zx.typed.v1": helpers }).exports.run;
  }
  const fib = compile("fib");
  assert.equal(fib(0, 20), 6765);
  assert.throws(() => fib(-1, 1), /trap 0 line/);
  const mix = compile("mix");
  let hash = 2166136261;
  for (let i = 0; i < 1000; i++) {
    assert.equal(mix(0, i) >>> 0, hash >>> 0);
    hash = Math.imul(hash ^ (i & 255), 16777619);
    hash = (hash << 13) | (hash >>> 19);
  }
  const single = compile("single");
  let sum = 0;
  for (let i = 1; i < 300; i++) {
    assert.equal(single(0, i), sum);
    sum = Math.fround(sum + Math.fround(1 / i));
  }
  const wide = compile("wide");
  let value = 1n;
  for (let i = 1n; i < 200n; i++) {
    assert.equal(wide(0, Number(i)), value);
    value = BigInt.asIntN(64, value * 1103515245n + i / 3n - ((value >> 7n) % 1000n));
  }
  const add = compile("sum");
  for (const address of [80, 65536]) {
    if (address === 65536) {
      memory.grow(1);
    }
    base = address;
    const words = new Int32Array(memory.buffer, base, 32);
    words.set([3, 5, 7], 29);
    assert.equal(add(0, 116, 3), 15);
    assert.throws(() => add(0, 117, 3), /bounds 4 line/);
    assert.throws(() => add(0, -1, 1), /bounds 4 line/);
  }
  const primes = compile("primes");
  arenaSize = 32768;
  assert.equal(primes(0, 100), 25);
  globalBase = 4096;
  assert.equal(primes(0, 5000), 669);
  for (const name of ["printf"]) {
    const refused = spawnSync(executable, [image, name], { env });
    assert.equal(refused.status, 2, refused.stderr.toString());
    assert.equal(refused.stdout.length, 0);
  }
  // Cross the small-group threshold and revisit each callee through recursion
  // and another direct edge. The writer must keep a single stable body index.
  const fan = path.join(work, "fan.c");
  const ids = Array.from({ length: 96 }, (_, i) => i);
  fs.writeFileSync(
    fan,
    [
      ...ids.map(
        (i) => `static int callee${i}(int x){return x ? 1+callee${i}(x-1) : ${i};}`
      ),
      "static int total(int n){int s=0;",
      ...ids.map((i) => `s+=callee${i}(n);`),
      ...ids.toReversed().map((i) => `s+=callee${i}(n+1);`),
      "return s;} int main(void){return total(2);}"
    ].join("\n")
  );
  execFileSync("build/ziran-compile", ["build", fan, "-o", image], {
    env: { ...process.env, ZIRAN_ROOT: process.cwd() }
  });
  const total = compile("total");
  assert.equal(
    total(0, 2),
    ids.reduce((sum, i) => sum + 2 * i + 5, 0)
  );
  const snapshot = path.join(work, "previous");
  function incremental(name, count) {
    const result = spawnSync(executable, [image, name, snapshot, String(count)], {
      env
    });
    assert.equal(result.status, 0, result.stderr.toString());
    return new WebAssembly.Instance(new WebAssembly.Module(result.stdout), {
      "zx.typed.v1": helpers
    }).exports.run;
  }
  const original = fs.readFileSync(fan, "utf8");
  function edit(code) {
    fs.writeFileSync(fan, code);
    execFileSync("build/ziran-compile", ["build", fan, "-o", image], {
      env: { ...process.env, ZIRAN_ROOT: process.cwd() }
    });
  }
  const baseline = total(0, 2);
  assert.equal(incremental("total", 0)(0, 2), baseline);
  assert.equal(incremental("total", 97)(0, 2), baseline);
  edit(original.replace(" : 42;", " : 142;"));
  assert.equal(incremental("total", 96)(0, 2), baseline + 200);
  // Swap traversal order without moving the callee definitions. Recursive
  // calls in reused bodies must bind to the new function indexes.
  edit(
    original
      .replace("s+=callee0(n);", "s+=callee37(n);")
      .replace("s+=callee37(n+1);", "s+=callee0(n+1);")
  );
  assert.equal(incremental("total", 95)(0, 2), baseline);
  fs.truncateSync(snapshot, fs.statSync(snapshot).size - 1);
  assert.equal(incremental("total", 0)(0, 2), baseline);
  // Change one signature. The caller and the changed body must both miss.
  edit(original.replace("int callee42(int x)", "int callee42(long long x)"));
  assert.equal(incremental("total", 95)(0, 2), baseline);
  edit("\n" + original);
  assert.equal(incremental("total", 0)(0, 2), baseline);
  const reads = `static int load(int *p,int n){if(n) return load(p,n-1);return *p;}
static int other(int n){if(n) return other(n-1);return 3;}
static int run(int *p,int n){if(n) return run(p,n-1);return other(n)+load(p,n);}
int main(void){int x=8;return run(&x,1);}`;
  new Int32Array(memory.buffer, base, 2).set([8, 13]);
  edit(reads);
  assert.equal(incremental("run", 0)(0, 0), 11);
  assert.equal(incremental("run", 3)(0, 0), 11);
  // The first callee now reads a global, so the later cached load needs
  // different helper indices as well as the shared memory import.
  helpers.zx_global_bits = () => BigInt(globalBase);
  edit("static int value=4;" + reads.replace("return 3;", "return value;"));
  assert.equal(incremental("run", 2)(0, 0), globalBase + 8);
  edit(reads);
  assert.equal(incremental("run", 2)(0, 4), 16);
  console.log(
    "PASS incremental Wasm: cold parity, 96 reused bodies after one edit, reordered calls, signatures, lines and truncated records"
  );
  console.log(
    "PASS direct Wasm from verified ZX: recursion, shared callees, depth trap, i32, f32, i64, global relocation, checked memory growth and refusals"
  );
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
