import type { Probes } from "./probes.ts";

// Use identical non-monotonic input for arrays and each numeric representation.
// Inspect mutation, callback order and returned elements, not just method presence.
export function arrays(p: Probes) {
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
    const typed = !["Array", "ReadonlyArray"].includes(name);
    const big = name.startsWith("Big");
    const n = (value: number) => `${value}${big ? "n" : ""}`;
    const data = `[${[3, 1, 2, 1].map(n).join(", ")}]`;
    const init = typed
      ? `const a = new ${name}(${data});`
      : `const a: ${name}<number> = ${data};`;
    function test(member: string, expression: string, before = "") {
      p.run(`${name}.${member}`, `${init}\n${before}\nprint(${expression});`);
    }
    const two = n(2),
      one = n(1);
    // Avoid relying on join or another collection method to observe results.
    function sequence(member: string, args: string) {
      test(
        member,
        "b.length, b[0], b[1], b[b.length - 1], a[0], a[1]",
        `const b = a.${member}(${args});`
      );
    }
    sequence("filter", `v => v >= ${two}`);
    sequence("map", `v => v * ${two}`);
    sequence("slice", "1, -1");
    sequence("toReversed", "");
    sequence("toSorted", "");
    const common = {
      at: "a.at(-2)",
      entries: "a.entries().next().value?.[1]",
      every: `a.every(v => v >= ${two})`,
      find: `a.find(v => v > ${one})`,
      findIndex: `a.findIndex(v => v < ${two})`,
      findLast: `a.findLast(v => v > ${one})`,
      findLastIndex: `a.findLastIndex(v => v === ${one})`,
      includes: `a.includes(${one}, 2)`,
      indexOf: `a.indexOf(${one})`,
      join: 'a.join("-")',
      keys: "a.keys().next().value",
      lastIndexOf: `a.lastIndexOf(${one})`,
      length: "a.length",
      reduce: `a.reduce((total, v) => total + v, ${n(0)})`,
      reduceRight: `a.reduceRight((acc, v) => acc * ${n(10)} + v, ${n(0)})`,
      some: `a.some(v => v === ${two})`,
      toLocaleString: 'a.toLocaleString("en-US")',
      toString: "a.toString()",
      values: "a.values().next().value",
      with: `a.with(-2, ${n(8)})[2], a[2]`
    };
    for (const [member, expression] of Object.entries(common)) {
      test(member, expression);
    }
    test("forEach", "total", `let total = ${n(0)}; a.forEach(v => { total += v; });`);
    if (name !== "ReadonlyArray") {
      sequence("copyWithin", "1, 0, 2");
      sequence("fill", `${n(7)}, 1, 3`);
      sequence("reverse", "");
      sequence("sort", "");
    }
    if (!typed) {
      test("concat", "a.concat([9])[4], a.length");
      p.run(
        `${name}.flat`,
        `const a: ${name}<number[]> = [[1, 2], [3]]; const b = a.flat(); print(b.length, b[2]);`
      );
      sequence("flatMap", "v => [v, v + 1]");
      sequence("toSpliced", "1, 2, 9");
      continue;
    }
    p.run(name, `const a = new ${name}(${data}); print(a[0], a[3]);`);
    test("buffer", "a.buffer.byteLength");
    test("byteLength", "a.byteLength");
    test("byteOffset", "a.subarray(1).byteOffset");
    test("BYTES_PER_ELEMENT", "a.BYTES_PER_ELEMENT");
    test("valueOf", "a.valueOf() === a");
    test("set", "a[1], a[2]", `a.set([${n(8)}, ${n(9)}], 1);`);
    test("subarray", "a[1]", `const view = a.subarray(1); view[0] = ${n(6)};`);
    p.run(`${name}Constructor.BYTES_PER_ELEMENT`, `print(${name}.BYTES_PER_ELEMENT);`);
    p.run(
      `${name}Constructor.from`,
      `print(${name}.from(${data}, x => x + ${two})[0]);`
    );
    p.run(`${name}Constructor.of`, `print(${name}.of(${one}, ${two})[1]);`);
    p.run(
      `${name}Constructor.prototype`,
      `print(${name}.prototype.BYTES_PER_ELEMENT);`
    );
  }
  for (const [member, expression] of Object.entries({
    pop: "a.pop(), a.length",
    shift: "a.shift(), a[0]",
    splice: "a.splice(1, 2, 8)[1], a[1]",
    unshift: "a.unshift(9), a[0]"
  })) {
    p.run(`Array.${member}`, `const a = [4, 3, 2]; print(${expression});`);
  }
  p.run("Array", "print(new Array<number>(5).length);");
  p.run("ArrayConstructor.of", "print(Array.of(4).length, Array.of(4)[0]);");
  p.run(
    "ArrayConstructor.from",
    `function* count() { yield 1; yield 2; }
print(Array.from("abc", c => c + c)[1], Array.from(count()).join(), new Set(count()).size);`
  );
  p.run(
    "ArrayConstructor.fromAsync",
    `async function* count() { yield 1; yield 2; }
const source: AsyncIterable<number> = count();
const all: number[] = await Array.fromAsync(count());
const named: string[] = await Array.fromAsync(source, (n) => "n" + n);
print((await Array.fromAsync([Promise.resolve(4)]))[0] + all.join() + named.join());`,
    "41,2n1,n2",
    "",
    true
  );
  p.run("ArrayConstructor.prototype", "print(Array.prototype.length);");
  p.run(
    "ArrayLike.length",
    "const a: ArrayLike<number> = {0: 4, length: 1}; print(a.length);"
  );
  for (const [key, expression] of Object.entries({
    join: 'a.join(":")',
    length: "a.length",
    slice: "a.slice(1)[0]"
  })) {
    p.run(
      `ConcatArray.${key}`,
      `const a: ConcatArray<number> = [3, 4]; print(${expression});`
    );
  }

  // Retain the assignment and rejection checks alongside the executable probes.
  const halves = "a: Float16Array";
  p.result("Float16Array", "new Float16Array([1.5, 2])", "Float16Array");
  for (const [type, accesses] of Object.entries({
    number: [
      "length",
      "byteLength",
      "byteOffset",
      "BYTES_PER_ELEMENT",
      "indexOf(1)",
      "lastIndexOf(1)",
      "findIndex(x => x > 1)",
      "findLastIndex(x => x < 3)",
      "reduce((n, x) => n + x, 0)",
      "reduceRight((n, x) => n - x, 4)"
    ],
    "number | undefined": ["at(-1)", "find(x => x > 1)", "findLast(x => x < 3)"],
    ArrayBufferLike: ["buffer"],
    boolean: ["every(x => x > 0)", "includes(1.5)", "some(x => x < 0)"],
    string: ['join(":")', 'toLocaleString("en")', "toString()"],
    "ArrayIterator<[number, number]>": ["entries()"],
    "ArrayIterator<number>": ["keys()", "values()"],
    void: ["forEach(x => x + 1)", "set([1.5], 1)"],
    Float16Array: [
      "copyWithin(1, 0, 2)",
      "fill(1.5)",
      "filter(x => x > 1)",
      "map(x => x * 2)",
      "reverse()",
      "slice(1)",
      "sort()",
      "subarray(1)",
      "toReversed()",
      "toSorted()",
      "valueOf()",
      "with(0, 1.5)"
    ]
  })) {
    for (const access of accesses) {
      p.result(`Float16Array.${access.split("(")[0]}`, `a.${access}`, type, halves);
    }
  }
  for (const access of [
    "BYTES_PER_ELEMENT",
    "from([1.5])",
    "of(1.5, 2)",
    "prototype"
  ]) {
    p.result(
      `Float16ArrayConstructor.${access.split("(")[0]}`,
      `Float16Array.${access}`,
      access === "BYTES_PER_ELEMENT" ? "number" : "Float16Array"
    );
  }
  for (const [encoding, value] of [
    ["Base64", "SGk="],
    ["Hex", "4869"]
  ]) {
    const args = `("${value}")`;
    p.run(
      `Uint8ArrayConstructor.from${encoding}`,
      `const b=Uint8Array.from${encoding}${args}; print(b.length,b[0],b[1]);`
    );
    p.run(
      `Uint8Array.setFrom${encoding}`,
      `const b=new Uint8Array([9,8,7]); const r=b.setFrom${encoding}${args}; print(r.read,r.written,b[0],b[1],b[2]);`
    );
    p.run(
      `Uint8Array.to${encoding}`,
      `print(new Uint8Array([72,105,255,0]).to${encoding}());`
    );
    p.result(
      `Uint8ArrayConstructor.from${encoding}`,
      `Uint8Array.from${encoding}${args}`,
      "Uint8Array"
    );
    p.result(
      `Uint8Array.setFrom${encoding}`,
      `a.setFrom${encoding}${args}`,
      "{read: number; written: number}",
      "a: Uint8Array"
    );
    p.result(
      `Uint8Array.to${encoding}`,
      `a.to${encoding}()`,
      "string",
      "a: Uint8Array"
    );
  }
}

export function buffers(p: Probes) {
  for (const name of ["ArrayBuffer", "SharedArrayBuffer"]) {
    p.run(name, `print(new ${name}(6).byteLength);`);
    p.run(
      `${name}Constructor.prototype`,
      `print(Object.getPrototypeOf(new ${name}(4)) === ${name}.prototype);`
    );
    p.result(
      `ArrayBufferTypes.${name}`,
      `new ${name}(2)`,
      `ArrayBufferTypes["${name}"]`
    );
    const setup = `const a = new ${name}(8, {maxByteLength: 16});`;
    for (const key of [
      "byteLength",
      "maxByteLength",
      name === "ArrayBuffer" ? "resizable" : "growable"
    ]) {
      p.run(`${name}.${key}`, `${setup} print(a.${key});`);
    }
    const method = name === "ArrayBuffer" ? "resize" : "grow";
    p.run(`${name}.${method}`, `${setup} a.${method}(12); print(a.byteLength);`);
    p.run(`${name}.slice`, `${setup} print(a.slice(2, 7).byteLength);`);
  }
  p.run(
    "ArrayBufferConstructor.isView",
    "print(ArrayBuffer.isView(new DataView(new ArrayBuffer(2))), ArrayBuffer.isView([]));"
  );
  p.run(
    "ArrayBuffer.detached",
    "const b = new ArrayBuffer(4); b.transfer(); print(b.detached);"
  );
  for (const method of ["transfer", "transferToFixedLength"]) {
    p.run(
      `ArrayBuffer.${method}`,
      `const b = new ArrayBuffer(4, {maxByteLength: 12}); const c = b.${method}(6); print(b.byteLength, c.byteLength, c.resizable);`
    );
  }
  const init = "const v = new DataView(new ArrayBuffer(16), 2, 12);";
  p.run("DataView", `${init} print(v.byteLength);`);
  p.run(
    "DataViewConstructor.prototype",
    `${init} print(Object.getPrototypeOf(v) === DataView.prototype);`
  );
  for (const [key, access] of Object.entries({
    buffer: "buffer.byteLength",
    byteLength: "byteLength",
    byteOffset: "byteOffset"
  })) {
    p.run(`DataView.${key}`, `${init} print(v.${access});`);
    p.run(
      `ArrayBufferView.${key}`,
      `${init} const a: ArrayBufferView = v; print(a.${access});`
    );
  }
  for (const kind of [
    "Int8",
    "Uint8",
    "Int16",
    "Uint16",
    "Int32",
    "Uint32",
    "Float16",
    "Float32",
    "Float64",
    "BigInt64",
    "BigUint64"
  ]) {
    const sample = kind.startsWith("Big")
      ? "513n"
      : kind.startsWith("Float")
        ? "1.25"
        : kind.endsWith("8")
          ? "233"
          : "513";
    const endian = kind.endsWith("8") ? "" : ", true";
    const write = `v.set${kind}(1, ${sample}${endian});`;
    p.run(
      `DataView.set${kind}`,
      `${init} ${write} print(new Uint8Array(v.buffer, 3, 8).join(":"));`
    );
    p.run(
      `DataView.get${kind}`,
      `${init} const bytes = new Uint8Array(v.buffer); bytes[3] = 255; bytes[4] = 2; print(v.get${kind}(1${endian}));`
    );
  }
  p.result("DataView.getFloat16", "v.getFloat16(1, true)", "number", "v: DataView");
  p.result("DataView.setFloat16", "v.setFloat16(1, 1.5, true)", "void", "v: DataView");
  const atomic = "const a = new Int32Array(new SharedArrayBuffer(8)); a[0] = 5;";
  for (const [key, args] of Object.entries({
    add: "a, 0, 3",
    sub: "a, 0, 2",
    and: "a, 0, 3",
    or: "a, 0, 2",
    xor: "a, 0, 7",
    compareExchange: "a, 0, 5, 8",
    exchange: "a, 0, 7",
    isLockFree: "4",
    load: "a, 0",
    notify: "a, 0, 1",
    store: "a, 0, 4",
    wait: "a, 0, 1, 0",
    waitAsync: "a, 0, 1, 0"
  })) {
    p.run(
      `Atomics.${key}`,
      `${atomic} print(Atomics.${key}(${args})${key === "waitAsync" ? ".value" : ""}, a[0]);` +
        (key === "wait"
          ? `const wide = new BigInt64Array(new SharedArrayBuffer(16));
             wide[1] = 4294967296n;
             print(Atomics.wait(a, 0, 5, 1), Atomics.wait(wide, 1, 0n, 1),
                   Atomics.wait(wide, 1, 4294967296n, 1), Atomics.notify(a, 0));`
          : "")
    );
  }
  p.run("Atomics", `${atomic} print(Atomics.load(a, 0));`);
  p.result("Atomics.pause", "Atomics.pause(1)", "void");
}
