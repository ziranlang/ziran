import type { Probes } from "./probes.ts";

export function collections(p: Probes) {
  insertions(p);
  for (const name of ["Map", "ReadonlyMap"]) {
    const setup = `const m: ${name}<string, number> = new Map([["a", 1], ["b", 2]]);`;
    for (const [key, read] of Object.entries({
      entries: "entries().next().value?.[1]",
      get: 'get("b")',
      has: 'has("c")',
      keys: "keys().next().value",
      size: "size",
      values: "values().next().value"
    })) {
      p.run(`${name}.${key}`, `${setup} print(m.${read});`);
    }
    p.run(
      `${name}.forEach`,
      `${setup} let s = ""; m.forEach((v, k) => { s += k + v; }); print(s);`
    );
  }
  p.run("Map.clear", "const m = new Map([[1, 2]]); m.clear(); print(m.size);");
  p.run("Map.delete", "const m = new Map([[1, 2]]); print(m.delete(1), m.delete(1));");
  p.run(
    "Map.set",
    "const m = new Map([[1, 2]]); m.set(1, 5); print(m.get(1), m.size);"
  );
  p.run(
    "MapConstructor.groupBy",
    'print(Map.groupBy([1, 2, 3], v => v % 2).get(1)?.join(":"));'
  );
  for (const name of ["Set", "ReadonlySet", "ReadonlySetLike"]) {
    const setup = `const s: ${name}<number> = new Set([3, 1, 3]);`;
    for (const [key, read] of Object.entries({
      has: "has(1)",
      keys: "keys().next().value",
      size: "size"
    })) {
      p.run(`${name}.${key}`, `${setup} print(s.${read});`);
    }
    if (name === "ReadonlySetLike") {
      continue;
    }
    p.run(`${name}.entries`, `${setup} print(s.entries().next().value?.join(":"));`);
    p.run(`${name}.values`, `${setup} print(s.values().next().value);`);
    p.run(
      `${name}.forEach`,
      `${setup} let sum = 0; s.forEach(v => { sum += v; }); print(sum);`
    );
    for (const method of [
      "difference",
      "union",
      "intersection",
      "symmetricDifference"
    ]) {
      p.run(
        `${name}.${method}`,
        `${setup} print(Array.from(s.${method}(new Set([2, 3]))).join(":"));`
      );
    }
    for (const method of ["isDisjointFrom", "isSubsetOf", "isSupersetOf"]) {
      p.run(
        `${name}.${method}`,
        `${setup} print(s.${method}(new Set([3])), s.${method}(new Set([2])));`
      );
    }
  }
  p.run("Set.add", "const s = new Set([3]); s.add(4).add(3); print(s.size, s.has(4));");
  p.run("Set.clear", "const s = new Set([3]); s.clear(); print(s.size);");
  p.run("Set.delete", "const s = new Set([3]); print(s.delete(3), s.has(3));");
  for (const name of ["WeakMap", "WeakSet"]) {
    const setup = `const key = {}; const w = new ${name}(${name === "WeakMap" ? "[[key, 8]]" : "[key]"});`;
    p.run(name, `${setup} print(w.has(key), w.has({}));`);
    p.run(`${name}.delete`, `${setup} print(w.delete(key), w.delete(key));`);
    p.run(`${name}.has`, `${setup} print(w.has({}), w.has(key));`);
  }
  p.run(
    "WeakMap.get",
    "const key = {}; const m = new WeakMap([[key, 8]]); print(m.get(key), m.get({}));"
  );
  p.run(
    "WeakMap.set",
    "const key = {}; const m = new WeakMap<object, number>(); m.set(key, 7); print(m.get(key));"
  );
  p.run(
    "WeakSet.add",
    "const key = {}; const s = new WeakSet(); s.add(key); print(s.has(key));"
  );
  for (const name of ["Map", "WeakMap"]) {
    const params = `m: ${name}<object, number>, k: object`;
    p.result(`${name}.getOrInsert`, "m.getOrInsert(k, 3)", "number", params);
    p.result(
      `${name}.getOrInsertComputed`,
      "m.getOrInsertComputed(k, () => 4)",
      "number",
      params
    );
  }
  p.field("WeakKeyTypes", "object", "{n: 1}", "4");
  p.field("WeakKeyTypes", "symbol", 'Symbol("k")', '"k"');
  p.run("WeakRef", "const x = {}; print(new WeakRef(x).deref() === x);");
  p.run(
    "WeakRef.deref",
    "const x = {n: 5}; const ref = new WeakRef(x); print(ref.deref()?.n);"
  );
  const registry =
    "const r = new FinalizationRegistry<number>(() => {}); const key = {};";
  p.run(
    "FinalizationRegistry",
    `${registry} print(r instanceof FinalizationRegistry);`
  );
  p.run(
    "FinalizationRegistry.register",
    `${registry} r.register(key, 3, key); print(r.unregister(key));`
  );
  p.run(
    "FinalizationRegistry.unregister",
    `${registry} r.register(key, 3, key); print(r.unregister(key), r.unregister(key));`
  );
  for (const name of [
    "Set",
    "Map",
    "WeakSet",
    "WeakMap",
    "WeakRef",
    "FinalizationRegistry"
  ]) {
    const args =
      name === "WeakRef" ? "{}" : name === "FinalizationRegistry" ? "() => {}" : "";
    p.run(
      `${name}Constructor.prototype`,
      `print(Object.getPrototypeOf(new ${name}(${args})) === ${name}.prototype);`
    );
  }
}

export function iterators(p: Probes) {
  // An iterable may return a separate iterator. The other protocols retain
  // their own iterator interface, including the next value's element type.
  for (const owner of [
    "AsyncGenerator",
    "AsyncIterable",
    "AsyncIterableIterator",
    "AsyncIteratorObject",
    "IteratorObject"
  ]) {
    const sync = owner === "IteratorObject";
    const method = sync ? "iterator" : "asyncIterator";
    const result = owner === "AsyncIterable" ? "AsyncIterator" : owner;
    p.result(
      `${sync ? "global." : ""}${owner}.[Symbol.${method}]`,
      `source[Symbol.${method}]()`,
      `${result}<number>`,
      `source: ${owner}<number>`
    );
  }
  for (const prefix of ["", "Async"]) {
    const async = prefix === "Async";
    const pause = async ? "await " : "";
    const generator = `${async ? "async " : ""}function* numbers() { try { yield 2; } catch (e) { yield 7; } return 9; }`;
    for (const kind of ["Generator", "Iterator"]) {
      const owner = prefix + kind;
      const init = `const g: ${owner}<number, number, unknown> = numbers();`;
      p.run(
        `${owner}.next`,
        `${init} print((${pause}g.next()).value);`,
        "2",
        generator,
        async
      );
      p.run(
        `${owner}.return`,
        `${init} ${pause}g.next(); const r = ${pause}g.return!(5); print(r.value, r.done);`,
        "5 true",
        generator,
        async
      );
      p.run(
        `${owner}.throw`,
        `${init} ${pause}g.next(); print((${pause}g.throw!(4)).value);`,
        "7",
        generator,
        async
      );
    }
    const fn = `${prefix}GeneratorFunction`;
    for (const constructor of [false, true]) {
      const owner = fn + (constructor ? "Constructor" : "");
      p.result(`${owner}.name`, "f.name", "string", `f: ${owner}`);
      p.result(`${owner}.length`, "f.length", "number", `f: ${owner}`);
      p.result(
        `${owner}.prototype`,
        "f.prototype",
        constructor ? fn : `${prefix}Generator`,
        `f: ${owner}`
      );
    }
  }
  for (const done of [true, false]) {
    const name = done ? "IteratorReturnResult" : "IteratorYieldResult";
    for (const key of ["done", "value"]) {
      p.run(
        `${name}.${key}`,
        `const item: ${name}<number> = {done: ${done}, value: 4}; print(item.${key});`
      );
    }
  }
  p.run("global.Iterator", "print([4, 5].values() instanceof Iterator);");
  p.run(
    "global.IteratorConstructor.from",
    "print(Iterator.from([4, 5]).next().value);"
  );
  const init = "const it = Iterator.from([2, 4, 1]);";
  for (const [method, read] of Object.entries({
    drop: "drop(1).next().value",
    every: "every(x => x > 1)",
    filter: "filter(x => x > 2).next().value",
    find: "find(x => x < 2)",
    flatMap: 'flatMap(x => [x, x + 1]).toArray().join(":")',
    map: "map(x => x * 2).next().value",
    reduce: "reduce((a, b) => a + b, 0)",
    some: "some(x => x < 2)",
    take: 'take(2).toArray().join(":")',
    toArray: 'toArray().join(":")'
  })) {
    p.run(`global.IteratorObject.${method}`, `${init} print(it.${read});`);
  }
  p.run(
    "global.IteratorObject.forEach",
    `${init} let sum = 0; it.forEach(x => { sum += x; }); print(sum);`
  );
}

export function insertions(p: Probes) {
  for (const name of ["Map", "WeakMap"]) {
    const init = `const m = new ${name}<object, number>(); const key = {};`;
    p.run(
      `${name}.getOrInsert`,
      `${init} print(m.getOrInsert(key,3),m.getOrInsert(key,4),m.get(key));`
    );
    p.run(
      `${name}.getOrInsertComputed`,
      `${init} let count=0; const make=(k:object)=>{count++;return k===key?7:0;}; print(m.getOrInsertComputed(key,make),m.getOrInsertComputed(key,make),count);`
    );
  }
  for (const [field, expr] of [
    ["object", "{}"],
    ["symbol", 'Symbol("key")']
  ]) {
    p.run(
      `WeakKeyTypes.${field}`,
      `const key:WeakKeyTypes["${field}"]=${expr}; const m=new WeakMap();m.set(key,17);print(m.has(key),m.get(key),m.delete(key),m.has(key));`
    );
  }
  for (const name of ["ArrayBuffer", "SharedArrayBuffer"]) {
    p.run(
      `ArrayBufferTypes.${name}`,
      `const buf:ArrayBufferTypes["${name}"]=new ${name}(8); const bytes=new Uint8Array(buf);bytes[1]=19; print(buf.byteLength, new Uint8Array(buf)[1]);`
    );
  }
  p.run(
    "ArrayConstructor.isArray",
    "print(Array.isArray([]),Array.isArray({length:0}),Array.isArray(new Uint8Array(2)));"
  );
  p.run(
    "RegExpConstructor.escape",
    'const escaped=RegExp.escape("a.b-c");print(escaped,new RegExp(escaped).test("a.b-c"));'
  );
  p.run("Reflect", 'print(typeof Reflect, Reflect.get({a:9},"a"));');
  p.run("escape", 'print(escape("a b/λ"));');
  p.run("unescape", 'print(unescape("a%20b/%u03BB"));');
}
