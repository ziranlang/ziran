import type { Probes } from "./probes.ts";

export function symbols(p: Probes) {
  protocols(p);
  for (const name of [
    "Array",
    "ReadonlyArray",
    "Int8Array",
    "Uint8Array",
    "Uint8ClampedArray",
    "Int16Array",
    "Uint16Array",
    "Int32Array",
    "Uint32Array",
    "Float16Array",
    "Float32Array",
    "Float64Array",
    "BigInt64Array",
    "BigUint64Array"
  ]) {
    const plain = name === "Array" || name === "ReadonlyArray";
    const values = name.startsWith("Big") ? "[3n, 1n]" : "[3, 1]";
    const setup = plain
      ? `const a: ${name}<number> = ${values};`
      : `const a = new ${name}(${values});`;
    p.run(
      `${name}.[Symbol.iterator]`,
      `${setup} const i = a[Symbol.iterator](); print(i.next().value, i.next().value, i.next().done);`
    );
    if (!plain) {
      p.run(
        `${name}.[Symbol.toStringTag]`,
        `${setup} const tag: "${name}" = a[Symbol.toStringTag]; print(tag);`
      );
    }
  }
  for (const name of ["Map", "ReadonlyMap"]) {
    p.run(
      `${name}.[Symbol.iterator]`,
      `const m: ${name}<string, number> = new Map([["x", 7]]); const i = m[Symbol.iterator](); const pair = i.next().value; print(pair?.[0], pair?.[1], i.next().done);`
    );
  }
  for (const name of ["Set", "ReadonlySet"]) {
    p.run(
      `${name}.[Symbol.iterator]`,
      `const s: ${name}<number> = new Set([2, 2, 1]); const i = s[Symbol.iterator](); print(i.next().value, i.next().value, i.next().done);`
    );
  }
  p.run(
    "String.[Symbol.iterator]",
    `const i = "🌿a"[Symbol.iterator](); print(i.next().value, i.next().value, i.next().done);`
  );
  for (const [name, expression] of Object.entries({
    Map: "new Map()",
    Set: "new Set()",
    WeakMap: "new WeakMap()",
    WeakSet: "new WeakSet()",
    WeakRef: "new WeakRef({})",
    FinalizationRegistry: "new FinalizationRegistry(() => {})",
    ArrayBuffer: "new ArrayBuffer(4)",
    SharedArrayBuffer: "new SharedArrayBuffer(4)",
    DataView: "new DataView(new ArrayBuffer(4))"
  })) {
    p.run(
      `${name}.[Symbol.toStringTag]`,
      `const value = ${expression}; print(value[Symbol.toStringTag]);`
    );
  }
}

export function protocols(p: Probes) {
  for (const name of [
    "Array",
    "ArrayBuffer",
    "Map",
    "Promise",
    "RegExp",
    "Set",
    "SharedArrayBuffer"
  ]) {
    p.run(
      `${name}Constructor.[Symbol.species]`,
      `print(${name}[Symbol.species] === ${name});`
    );
  }
  for (const [name, value] of Object.entries({
    Atomics: "Atomics",
    BigInt: "12n",
    JSON: "JSON",
    Math: "Math",
    Promise: "Promise.resolve(1)",
    Symbol: 'Symbol("tag")'
  })) {
    p.run(
      `${name}.[Symbol.toStringTag]`,
      `const v=${value};print(v[Symbol.toStringTag]);`
    );
  }
  for (const [name, value] of Object.entries({
    ArrayIterator: "[3,4].values()",
    MapIterator: 'new Map([["abc", 4]]).values()',
    SetIterator: "new Set([4,5]).values()",
    StringIterator: '"xy"[Symbol.iterator]()',
    RegExpStringIterator: '"abc".matchAll(/q/g)',
    Generator: "(function*(){yield 3;})()",
    IterableIterator: "[2,3].values()",
    IteratorObject: "[7,8].values()"
  })) {
    const type =
      name === "IterableIterator" || name === "IteratorObject"
        ? `: ${name}<number>`
        : "";
    p.run(
      `${name}.[Symbol.iterator]`,
      `const i${type}=${value}; const same=i[Symbol.iterator]();print(same===i,same.next().done);`
    );
  }
  p.run(
    "Iterable.[Symbol.iterator]",
    "const a:Iterable<number>=[7,9]; const i=a[Symbol.iterator]();print(i.next().value,i.next().value,i.next().done);"
  );
  p.run(
    "Function.[Symbol.hasInstance]",
    "print(Array[Symbol.hasInstance]([]),Array[Symbol.hasInstance]({}));"
  );
  p.run(
    "Symbol.[Symbol.toPrimitive]",
    'const s=Symbol("x");print(s[Symbol.toPrimitive]("default")===s);'
  );
  p.run(
    "Disposable.[Symbol.dispose]",
    "let n=0;const item:Disposable={[Symbol.dispose](){n++;}};item[Symbol.dispose]();print(n);"
  );
  p.run(
    "AsyncDisposable.[Symbol.asyncDispose]",
    "let n=0;const item:AsyncDisposable={async [Symbol.asyncDispose](){n++;}};await item[Symbol.asyncDispose]();print(n);",
    undefined,
    "",
    true
  );
  for (const [key, expr] of Object.entries({
    match: '(/x/g)[Symbol.match]("x_x")?.length',
    matchAll: '(/x/g)[Symbol.matchAll]("ax").next().value?.index',
    replace: '(/x/g)[Symbol.replace]("x_x","y")',
    search: '(/x/)[Symbol.search]("abx")',
    split: '(/x/)[Symbol.split]("axb").join(":")'
  })) {
    p.run(`RegExp.[Symbol.${key}]`, `print(${expr});`);
  }
}
