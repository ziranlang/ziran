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

// A failed script declaration must leave the entire binding set available.
const declare = runtime.readProperty(globalThis, "[[Declare]]");
const names = runtime.readProperty(globalThis, "[[Names]]");
let current = 3;
const get = () => current;
const set = (value) => {
  current = value;
};
assert.throws(() => declare("zxFresh", get, set, "zxFresh", get, set), SyntaxError);
assert.equal(Object.hasOwn(names, "zxFresh"), false);
assert.throws(() => declare("zxFresh", get, set, "zxBad", 1, set), TypeError);
assert.equal(Object.hasOwn(names, "zxFresh"), false);
declare("zxFresh", get, set, "__proto__", get, undefined);
assert.equal(names.zxFresh, 3);
names.zxFresh = 4;
assert.equal(names.__proto__, 4);
assert.deepEqual(Object.keys(names), []);
assert.throws(() => declare("zxFresh", undefined, undefined), SyntaxError);
console.log("PASS atomic script declarations");

// Registration may follow a script that saved or replaced a realm method.
const patternRealm = new Runtime(program);
const prototype = patternRealm.stringPrototype;
const match = prototype.match;
assert.equal(match.call("abc", "b")[0], "b");
assert.notEqual(match, runtime.stringPrototype.match);
Object.defineProperty(prototype, "match", {
  get() {
    throw Error("method registration observed a guest getter");
  }
});
const dispatch = (receiver, args, method) => [receiver, args[0], method];
patternRealm.builtin(287)(64, "match", 1, dispatch);
assert.deepEqual(match.call("abc", "b"), ["abc", "b", match]);
assert.equal(runtime.stringPrototype.match.call("abc", "b")[0], "b");
console.log("PASS realm-local string method registration");

const setState = runtime.builtin(276);
const getState = runtime.builtin(277);
const key = runtime.dates.key;
const parent = runtime.dates.parent;
const made = setState(undefined, key, "Date", 17, parent);
assert.equal(Date.prototype.getTime.call(made), 17);
assert.equal(Object.getPrototypeOf(made), parent);
setState(made, key, "Date", 18);
assert.equal(getState(made, key), 18);
assert.equal(Date.prototype.getTime.call(made), 18);
const clone = runtime.readProperty(globalThis, "structuredClone")([made, made]);
assert.equal(clone[0], clone[1]);
assert.equal(Object.getPrototypeOf(clone[0]), parent);
assert.equal(getState(clone[0], key), 18);
assert.equal(Date.prototype.getTime.call(clone[0]), 18);
const sealed = Object.preventExtensions(new Date(43));
assert.throws(() => runtime.readProperty({ sealed }, "sealed"), TypeError);
assert.equal(getState(sealed, key), undefined);
assert.equal(Object.getPrototypeOf(sealed), Date.prototype);
console.log("PASS created, cloned and rejected host object state");
const clean = new Runtime(program);
assert.throws(() => clean.builtin(276)(undefined, null, "Date", 1, parent));
assert.equal(clean.dates, undefined);
