import type { Probes } from "./probes.ts";

export function symbols(p: Probes) {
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
