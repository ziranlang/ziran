import type { Probes } from "./probes.ts";

export function intrinsics(p: Probes) {
  // Compare the actual constructor reached through an instance's prototype.
  // The second comparison also catches a shared, generic Object constructor.
  for (const [name, expression] of Object.entries({
    AggregateError: 'new AggregateError([], "failed")',
    Array: "[1, 2]",
    ArrayBuffer: "new ArrayBuffer(8)",
    BigInt: "12n",
    Boolean: "false",
    DataView: "new DataView(new ArrayBuffer(8))",
    Error: 'new Error("failed")',
    FinalizationRegistry: "new FinalizationRegistry(() => {})",
    Function: "function sample() {}",
    Map: "new Map()",
    Number: "42",
    Promise: "Promise.resolve(1)",
    RegExp: "/xy/i",
    Set: "new Set()",
    SharedArrayBuffer: "new SharedArrayBuffer(8)",
    String: '"word"',
    Symbol: 'Symbol("s")',
    WeakMap: "new WeakMap()",
    WeakRef: "new WeakRef({})",
    WeakSet: "new WeakSet()"
  })) {
    p.run(
      `${name}.constructor`,
      `const value = ${expression}; const ctor: Function = value.constructor; print(ctor === ${name}, ctor === Object);`,
      "true false"
    );
  }
  p.run(
    "AggregateError.message",
    'print(new AggregateError([], "bad").message);',
    "bad"
  );
  p.run(
    "AggregateError.name",
    'print(new AggregateError([], "bad").name);',
    "AggregateError"
  );
  p.run("Boolean.toString", "print(true.toString(), false.toString());", "true false");
  p.run(
    "Error.toString",
    'print(new Error("bad").toString(), new Error().toString());',
    "Error: bad Error"
  );
  p.run(
    "RegExp.toString",
    'print(/a+b/ig.toString(), new RegExp("").toString());',
    "/a+b/gi /(?:)/"
  );
  p.run(
    "globalThis",
    "print(globalThis.globalThis === globalThis, globalThis.Array === Array);",
    "true true"
  );
  p.run(
    "undefined",
    "let absent: undefined; print(absent === undefined, typeof undefined, undefined === null);",
    "true undefined false"
  );
  for (const [name, expression] of Object.entries({
    AsyncFunction: "async function sample() {}",
    AsyncGeneratorFunction: "async function* sample() { yield 1; }",
    GeneratorFunction: "function* sample() { yield 1; }"
  })) {
    p.run(
      `${name}.constructor`,
      `const fn = ${expression}; print(fn.constructor.name, fn.constructor === Function);`,
      `${name} false`
    );
  }
  p.run(
    "AsyncFunction.prototype",
    "const f = async () => 1; const g = async () => 2; print(Object.getPrototypeOf(f) === Object.getPrototypeOf(g), Object.getPrototypeOf(f) === Function.prototype);",
    "true false"
  );
  p.run(
    "Iterator.prototype",
    "print(Object.getPrototypeOf(Object.getPrototypeOf([1].values())) === Iterator.prototype);",
    "true"
  );
  p.run(
    "Iterator.constructor",
    "print(Iterator.prototype.constructor === Iterator, Iterator.prototype.constructor === Object);",
    "true false"
  );
  p.run(
    "Object.__proto__",
    "const proto = { x: 1 }; const o = Object.create(proto); print(o.__proto__ === proto, o.x);",
    "true 1"
  );
  p.run(
    "Object.__defineGetter__",
    'const o = Object.create(Object.prototype); o.__defineGetter__("x", () => 12); print(o.x);',
    "12"
  );
  p.run(
    "Object.__defineSetter__",
    'const o = Object.create(Object.prototype); let n = 0; o.__defineSetter__("x", (x: number) => { n = x; }); o.x = 13; print(n);',
    "13"
  );
  for (const [name, field, callback] of [
    ["__lookupGetter__", "get", "() => 7"],
    ["__lookupSetter__", "set", "(x: number) => {}"]
  ]) {
    p.run(
      `Object.${name}`,
      `const fn = ${callback}; const proto = Object.defineProperty({}, "x", { ${field}: fn }); const o = Object.create(proto); print(o.${name}("x") === fn, o.${name}("y") === undefined);`,
      "true true"
    );
  }
}
