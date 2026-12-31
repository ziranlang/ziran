import type { Probes } from "./probes.ts";

export function objects(p: Probes) {
  p.run("Object", "print(Object(3).valueOf());");
  for (const [member, read] of Object.entries({
    constructor: "constructor === Object",
    hasOwnProperty: 'hasOwnProperty("n")',
    isPrototypeOf: "isPrototypeOf(Object.create(o))",
    propertyIsEnumerable: 'propertyIsEnumerable("n")',
    toLocaleString: "toLocaleString()",
    toString: "toString()",
    valueOf: "valueOf() === o"
  })) {
    p.run(`Object.${member}`, `const o = {n: 4}; print(o.${read});`);
  }
  for (const [member, read] of Object.entries({
    assign: "assign(o, {n: 8}).n, o.n",
    create: "create(o).n",
    defineProperties: "defineProperties(o, {n: {value: 5}}).n",
    defineProperty: 'defineProperty(o, "n", {value: 7}).n',
    entries: "entries(o)[0][1]",
    freeze: 'getOwnPropertyDescriptor(Object.freeze(o), "n")?.writable',
    fromEntries: 'fromEntries([["n", 4]]).n',
    getOwnPropertyDescriptor: 'getOwnPropertyDescriptor(o, "n")?.value',
    getOwnPropertyDescriptors: "getOwnPropertyDescriptors(o).n.enumerable",
    getOwnPropertyNames: "getOwnPropertyNames(o)[0]",
    getOwnPropertySymbols: 'getOwnPropertySymbols({[Symbol("x")]: 1})[0].description',
    getPrototypeOf: "getPrototypeOf(o) === Object.prototype",
    groupBy: "groupBy([1, 2, 3], x => x % 2)?.[1]?.length",
    hasOwn: 'hasOwn(o, "n")',
    is: "is(-0, 0), Object.is(NaN, NaN)",
    isExtensible: "isExtensible(o)",
    isFrozen: "isFrozen(Object.freeze(o))",
    isSealed: "isSealed(Object.seal(o))",
    preventExtensions: "isExtensible(Object.preventExtensions(o))",
    prototype: 'prototype.hasOwnProperty.call(o, "n")',
    seal: 'getOwnPropertyDescriptor(Object.seal(o), "n")?.configurable',
    setPrototypeOf: "setPrototypeOf({}, o).n",
    values: "values(o)[0]"
  })) {
    p.run(`ObjectConstructor.${member}`, `const o = {n: 4}; print(Object.${read});`);
  }
  for (const type of ["PropertyDescriptor", "TypedPropertyDescriptor"]) {
    for (const [member, field, action] of [
      ["configurable", "configurable: true", "print(delete o.n);"],
      ["enumerable", "enumerable: true", "print(Object.keys(o)[0]);"],
      ["value", "value: 5", "print(o.n);"],
      ["writable", "value: 2, writable: true", "o.n = 7; print(o.n);"],
      ["get", "get: () => 8", "print(o.n);"],
      ["set", "set: (v: number) => { saved = v; }", "o.n = 9; print(saved);"]
    ]) {
      const annotation = type === "PropertyDescriptor" ? type : type + "<number>";
      p.run(
        `${type}.${member}`,
        `let saved = 0; const o: {n?: number} = {}; const d: ${annotation} = {${field}}; Object.defineProperty(o, "n", d); ${action}`
      );
    }
  }
  p.run("Proxy", "const q = new Proxy({n: 2}, {get: t => t.n * 3}); print(q.n);");
  p.run(
    "ProxyConstructor.revocable",
    "const r = Proxy.revocable({n: 5}, {}); print(r.proxy.n); r.revoke(); try { print(r.proxy.n); } catch (e) { print(e instanceof TypeError); }"
  );
  // Drive each trap through the corresponding standard internal operation.
  // The marker distinguishes a real handler call from direct target access.
  for (const [trap, target, handler, operation] of [
    ["apply", "(n: number) => n * 2", "return 9;", "apply(q, undefined, [4])"],
    ["construct", "class Item { n = 4; }", "return {n: 8};", "construct(q, []).n"],
    ["defineProperty", "{}", "return false;", 'defineProperty(q, "n", {value: 3})'],
    ["deleteProperty", "{n: 2}", "return false;", 'deleteProperty(q, "n")'],
    ["get", "{n: 3}", "return 7;", 'get(q, "n")'],
    [
      "getOwnPropertyDescriptor",
      "{n: 2}",
      "return {configurable: true, value: 4};",
      'getOwnPropertyDescriptor(q, "n")?.value'
    ],
    ["getPrototypeOf", "{}", "return null;", "getPrototypeOf(q) === null"],
    ["has", "{n: 2}", "return false;", 'has(q, "n")'],
    ["isExtensible", "{}", "return true;", "isExtensible(q)"],
    ["ownKeys", "{n: 2}", 'return ["extra"];', "ownKeys(q)[0]"],
    ["preventExtensions", "{}", "return false;", "preventExtensions(q)"],
    ["set", "{n: 2}", "return false;", 'set(q, "n", 4)'],
    ["setPrototypeOf", "{}", "return false;", "setPrototypeOf(q, null)"]
  ]) {
    p.run(`Reflect.${trap}`, `const q = ${target}; print(Reflect.${operation});`);
    p.run(
      `ProxyHandler.${trap}`,
      `let called = 0; const q = new Proxy(${target}, {${trap}() { called++; ${handler} }}); print(Reflect.${operation}, called);`
    );
  }
}

export function functions(p: Probes) {
  p.run(
    "Function",
    'const sum = new Function("a", "b", "return a + b"); print(sum(2, 3));'
  );
  p.run(
    "FunctionConstructor.prototype",
    "print(Object.getPrototypeOf(() => 4) === Function.prototype);"
  );
  const sum = "function sum(this: {base: number}, n: number) { return this.base + n; }";
  for (const [name, access] of Object.entries({
    apply: "apply({base: 2}, [3])",
    bind: "bind({base: 3})(4)",
    call: "call({base: 4}, 5)"
  })) {
    p.run(
      `Function.${name}`,
      `const f: Function = sum; print(f.${access});`,
      undefined,
      sum
    );
    p.run(`CallableFunction.${name}`, `print(sum.${access});`, undefined, sum);
  }
  for (const [key, access] of Object.entries({
    apply: "apply(item, [2])",
    call: "call(item, 3)",
    bind: "bind(null, 4)"
  })) {
    p.result(
      `NewableFunction.${key}`,
      `C.${access}`,
      key === "bind" ? "new () => {n: number}" : "void",
      "C: new (n: number) => {n: number}, item: {n: number}"
    );
  }
  for (const [key, read] of Object.entries({
    length: "length",
    name: "name",
    prototype: "prototype.constructor === sum",
    toString: 'toString().includes("sum")'
  })) {
    p.run(`Function.${key}`, `print(sum.${read});`, undefined, sum);
  }
  for (const key of ["arguments", "caller"]) {
    p.run(
      `Function.${key}`,
      `try { print(sum.${key}); } catch (e) { print(e instanceof TypeError); }`,
      "true",
      sum
    );
  }
  p.run(
    "IArguments.length",
    "print(count(2, 3));",
    "2",
    "function count(a: number, b: number) { return arguments.length; }"
  );
  p.run(
    "IArguments.callee",
    "try { read(); } catch (e) { print(e instanceof TypeError); }",
    "true",
    "function read() { return arguments.callee; }"
  );
  p.field("ImportCallOptions", "assert", '{type: "json"}', "{type: 42}");
  // The pinned Node does not expose Symbol.metadata at runtime. Check the
  // nullable declaration without reading an ordinary property named undefined.
  p.result(
    "Function.[Symbol.metadata]",
    "fn[Symbol.metadata]",
    "DecoratorMetadata | null",
    "fn: Function",
    "DecoratorMetadata"
  );
  p.field("ImportCallOptions", "with", '{type: "json"}', "false");
}

export function decorators(p: Probes) {
  for (const [owner, kind] of Object.entries({
    ClassDecoratorContext: "class",
    ClassAccessorDecoratorContext: "accessor",
    ClassFieldDecoratorContext: "field",
    ClassGetterDecoratorContext: "getter",
    ClassSetterDecoratorContext: "setter",
    ClassMethodDecoratorContext: "method"
  })) {
    const params = `context: ${owner}`;
    p.result(`${owner}.kind`, "context.kind", `"${kind}"`, params, '"other"');
    p.result(
      `${owner}.name`,
      "context.name",
      kind === "class" ? "string | undefined" : "string | symbol",
      params
    );
    p.result(`${owner}.metadata`, "context.metadata", "DecoratorMetadata", params);
    p.result(
      `${owner}.addInitializer`,
      "context.addInitializer(function () {})",
      "void",
      params
    );
    if (kind !== "class") {
      p.result(
        `${owner}.access`,
        "context.access.has(instance)",
        "boolean",
        `${params}, instance: object`
      );
      for (const key of ["private", "static"]) {
        p.result(`${owner}.${key}`, `context.${key}`, "boolean", params);
      }
    }
  }
  for (const owner of [
    "ClassAccessorDecoratorResult",
    "ClassAccessorDecoratorTarget"
  ]) {
    const params = `accessor: ${owner}<{n: number}, number>, item: {n: number}`;
    const optional = owner.endsWith("Result") ? "!" : "";
    p.result(`${owner}.get`, `accessor.get${optional}.call(item)`, "number", params);
    p.result(`${owner}.set`, `accessor.set${optional}.call(item, 4)`, "void", params);
    if (optional) {
      p.result(`${owner}.init`, "accessor.init!.call(item, 3)", "number", params);
    }
  }
}
