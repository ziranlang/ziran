// Run with node --experimental-transform-types and a saved ZX image.
import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

const program = decode(fs.readFileSync(process.argv[2]));
const runtime = new Runtime(program);
runtime.documentLookup = () => null;
runtime.nameGlobals();
let reads = 0;
Object.defineProperty(globalThis, "zxTestGlobal", {
  configurable: true,
  get() {
    return ++reads;
  }
});
try {
  assert.equal(runtime.readProperty(globalThis, "zxTestGlobal"), 1);
  assert.equal(reads, 1);
} finally {
  delete globalThis.zxTestGlobal;
}

runtime.dates = { key: {}, parent: {} };
let probes = 0;
const ancestor = new Proxy(
  {},
  {
    getPrototypeOf() {
      throw Error("walked ancestor");
    }
  }
);
const item = new Proxy(
  {},
  {
    getPrototypeOf() {
      probes++;
      return ancestor;
    }
  }
);
assert.equal(runtime.readProperty({ item }, "item"), item);
assert.equal(probes, 1);
assert.equal(runtime.normalizeResult(item), item);
assert.equal(probes, 2);
const promise = Promise.resolve(42);
const guest = runtime.readProperty({ promise }, "promise");
assert.notEqual(guest, promise);
assert.equal(runtime.normalizeResult(promise), guest);
assert.equal(await guest, 42);
for (const parent of [Date.prototype, Promise.prototype]) {
  const fake = Object.create(parent);
  assert.equal(runtime.readProperty({ fake }, "fake"), fake);
}
const date = new Date(123);
Object.defineProperty(date, "getTime", {
  get() {
    throw Error("read overridden getTime");
  }
});
assert.equal(runtime.readProperty({ date }, "date"), date);
assert.equal(Object.getPrototypeOf(date), runtime.dates.parent);
assert.equal(Date.prototype.getTime.call(date), 123);
console.log("PASS web host reads, prototype traps, promises and dates");
