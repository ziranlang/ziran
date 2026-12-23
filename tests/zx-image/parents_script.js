// Shared objects such as Array.prototype, seen by a program. parents_script.py makes
// all of them with ziran/javascript/parents and compares with Node.
const any = (v) => v;
const show = (n, f) => {
  let t;
  try {
    t = String(f());
  } catch (e) {
    t = "throws " + e.name;
  }
  console.log(n + ": " + t);
};
const list = [3, 1, 2];
show("list ctor", () => any(list)[any("constructor")] === Array);
show("parent", () => Object.getPrototypeOf(list) === Array.prototype);
show("map", () => list.map((x) => x * 2).join("-"));
show("values", () => Array.prototype.values === Array.prototype[Symbol.iterator]);
show("text", () => any("abc")[any("constructor")] === String && [..."a😀b"].length);
show("text iterator", () => String.prototype[Symbol.iterator].call(123).next().value);
show("map tag", () => Object.prototype.toString.call(new Map()));
show("map size", () => {
  const m = new Map([[1, 2]]);
  return m.size + [...m.entries()].join();
});
show("set keys", () => Set.prototype.keys === Set.prototype.values);
show("number", () => any(5)[any("constructor")] === Number && (255).toString(16));
show("bool", () => any(true).toString() + any(true)[any("constructor")].name);
show("big", () => any(5n).toString() + Object.getPrototypeOf(5n)[Symbol.toStringTag]);
show("symbol", () => Symbol("q").description + Symbol("q").toString());
show(
  "iter tag",
  () =>
    Object.prototype.toString.call(list.values()) +
    Object.prototype.toString.call(""[Symbol.iterator]())
);
show(
  "iter chain",
  () =>
    Object.getPrototypeOf(Object.getPrototypeOf(list.values())) === Iterator.prototype
);
show("error", () => {
  try {
    any(null).x;
  } catch (e) {
    return (
      e instanceof TypeError &&
      e.name + e.constructor.name + Object.prototype.toString.call(e)
    );
  }
});
show(
  "error text",
  () =>
    String(new RangeError("no")) +
    Error.prototype.toString.call({ name: "N", message: "m" })
);
Object.prototype.extra = 1;
show("extra", () => any(list).extra + any("s").extra + any(4).extra);
delete Object.prototype.extra;
show("proto", () => ({ __proto__: { z: 4 } }).z + {}.__proto__.constructor.name);
const d = (o, k) => {
  const p = Object.getOwnPropertyDescriptor(o, k);
  return p
    ? [
        typeof (p.value ?? p.get),
        "value" in p ? p.writable : "accessor",
        p.enumerable,
        p.configurable
      ].join()
    : "none";
};
async function af() {}
function* g() {
  yield 1;
}
async function* ag() {
  yield 2;
}
show(
  "fn proto",
  () =>
    typeof Function.prototype +
    Function.prototype() +
    Function.prototype.name +
    Function.prototype.length
);
show(
  "fn ctor",
  () =>
    any(af).constructor.name +
    any(g).constructor.name +
    any(ag).constructor.name +
    any(() => 1).constructor.name
);
show("fn chain", () => [
  Object.getPrototypeOf(af.constructor) === Function,
  Object.getPrototypeOf(Object.getPrototypeOf(g)) === Function.prototype
]);
show("restricted", () => (() => 1).caller);
show("descriptors", () =>
  [
    d(Function.prototype, "constructor"),
    d(Function, "prototype"),
    d(Function.prototype, "caller"),
    d(Function.prototype, "call"),
    d(Function.prototype, Symbol.hasInstance)
  ].join(" ")
);
show("new fn", () => {
  const F = Function();
  return Object.getPrototypeOf(new F()) === F.prototype;
});
show("instanceof", () => {
  class A {}
  const B = A.bind(null);
  return [
    new A() instanceof A,
    new A() instanceof B,
    5 instanceof Number,
    Function.prototype[Symbol.hasInstance].call(A, new A()),
    Function.prototype[Symbol.hasInstance].call(5, 1)
  ];
});
show("gen chain", () => {
  const p = Object.getPrototypeOf(g.prototype);
  return [
    p === Object.getPrototypeOf(g).prototype,
    p.constructor === Object.getPrototypeOf(g),
    Object.getPrototypeOf(p) === Iterator.prototype,
    p[Symbol.toStringTag]
  ];
});
show("async gen chain", () => {
  const p = Object.getPrototypeOf(ag.prototype);
  return [
    p === Object.getPrototypeOf(ag).prototype,
    p[Symbol.toStringTag],
    typeof Object.getPrototypeOf(p)[Symbol.asyncIterator]
  ];
});
show("spread", () => [...g(), ...new Set([4]), ...new Map([[1, 2]])].join());
show("array desc", () => [
  d(Array.prototype, "map"),
  d(Array.prototype, "constructor"),
  d(Array.prototype, "length"),
  d(Array.prototype, Symbol.iterator),
  Array.isArray(Array.prototype)
]);
show("string desc", () => [
  d(String.prototype, "slice"),
  d(String.prototype, "length"),
  String.prototype.slice.name,
  String.prototype.slice.length,
  String.prototype[Symbol.iterator].name
]);
show(
  "number proto",
  () =>
    Number.prototype.valueOf() +
    Number.prototype.toFixed(1) +
    String.prototype.valueOf() +
    Boolean.prototype.valueOf()
);
show("map desc", () => [
  d(Map.prototype, "size"),
  d(Map.prototype, "get"),
  Object.getOwnPropertyDescriptor(Map.prototype, "size").get.name,
  d(Map.prototype, Symbol.toStringTag),
  Map.prototype.entries === Map.prototype[Symbol.iterator]
]);
show("weak", () => {
  const k = {};
  return (
    new WeakMap([[k, 5]]).get(k) +
    String(new WeakSet([k]).has(k)) +
    new WeakRef(k).deref().constructor.name +
    Object.prototype.toString.call(new WeakRef(k))
  );
});
show("iter desc", () => {
  const p = Object.getPrototypeOf([].values());
  return [d(p, "next"), d(p, Symbol.toStringTag), p.next.name, p.next.length];
});
show("wrong receiver", () => Object.getPrototypeOf([].values()).next.call({}));
show("map wrong", () => Map.prototype.get.call({}, 1));
show("errors", () =>
  [EvalError, RangeError, ReferenceError, SyntaxError, TypeError, URIError]
    .map((E) => {
      const e = new E("m");
      return [
        e.name,
        e.message,
        e.constructor === E,
        Object.getPrototypeOf(E.prototype) === Error.prototype,
        d(E.prototype, "name"),
        String(e)
      ].join();
    })
    .join(";")
);
show("aggregate", () => {
  const e = new AggregateError([1], "m");
  return e.name + e.errors + e.constructor.name;
});
show("class extends", () => {
  class X extends Error {}
  class L extends Array {
    sum() {
      return this.reduce((a, b) => a + b, 0);
    }
  }
  class M extends Map {
    twice(k) {
      return this.get(k) * 2;
    }
  }
  return [
    new X("q").name,
    new X("q") instanceof Error,
    L.from([1, 2]).sum(),
    L.from([1]).map((x) => x) instanceof L,
    new M([[1, 4]]).twice(1)
  ];
});
show("sort", () =>
  [3, 1, 2]
    .sort()
    .concat([9])
    .reverse()
    .flatMap((x) => [x, x])
    .slice(1, 4)
    .indexOf(3)
);
show("holes", () => {
  const a = [1, , 3];
  Array.prototype[1] = "p";
  const r = a[1];
  delete Array.prototype[1];
  return r;
});
show(
  "json",
  () =>
    JSON.stringify({ a: [1, "x", null, true], b: { c: 1 } }) +
    JSON.parse('{"z":[1]}').z.constructor.name
);
show(
  "regexp",
  () => "a1b2".replace(/\d/g, (x) => x * 2) + /b/.test("abc") + "abc".match(/b/).index
);
show("own names", () => Object.getOwnPropertyNames(Boolean.prototype).sort().join());
show(
  "null proto text",
  () => `${Object.create(null, { toString: { value: () => "np" } })}`
);
show("for in", () => {
  const r = [];
  for (const k in "ab") r.push(k);
  for (const k in [7, 8]) r.push(k);
  return r;
});
show("boxed", () => [
  new Number(4) + 1,
  new String("ab").length,
  Object("x") instanceof String,
  typeof Object(1n),
  new Boolean(false) ? 1 : 2
]);
show("species", () => [Array[Symbol.species] === Array, Map[Symbol.species] === Map]);
show("group", () =>
  Object.entries(Object.groupBy([1, 2, 3], (x) => (x % 2 ? "odd" : "even"))).join("|")
);
// Buffers and numeric arrays.
const bytes = Uint8Array.of(1, 2, 3);
show("bytes", () => [
  any(bytes).constructor === Uint8Array,
  bytes.map((x) => x * 2),
  bytes.length,
  bytes.byteLength,
  bytes.buffer.byteLength
]);
show("view desc", () => {
  const p = Object.getPrototypeOf(Uint8Array.prototype);
  return [
    d(p, "length"),
    d(p, "map"),
    d(p, Symbol.iterator),
    d(Uint8Array.prototype, "BYTES_PER_ELEMENT"),
    d(Uint8Array, "BYTES_PER_ELEMENT"),
    p.constructor.name,
    p.constructor.length
  ];
});
show("view chain", () => [
  Object.getPrototypeOf(Uint8Array) === Object.getPrototypeOf(Float64Array),
  Object.getPrototypeOf(Uint8Array).prototype ===
    Object.getPrototypeOf(Int8Array.prototype),
  Uint8Array.length,
  Uint8Array.name
]);
show("abstract", () => new (Object.getPrototypeOf(Uint8Array))());
show("view tag", () => [
  Object.prototype.toString.call(bytes),
  Object.prototype.toString.call(bytes.buffer),
  Object.prototype.toString.call(new DataView(bytes.buffer))
]);
show("data view", () => {
  const v = new DataView(new ArrayBuffer(8));
  v.setInt16(0, -2);
  v.setFloat32(4, 1.5, true);
  return [
    v.getUint16(0),
    v.getFloat32(4, true),
    v.byteLength,
    d(DataView.prototype, "getInt8"),
    DataView.prototype.setInt8.length
  ];
});
show("buffer", () => {
  const b = new ArrayBuffer(4, { maxByteLength: 8 });
  b.resize(6);
  return [
    b.byteLength,
    b.resizable,
    b.maxByteLength,
    b.slice(1, 3).byteLength,
    b.constructor === ArrayBuffer
  ];
});
show("shared buffer", () => {
  const b = new SharedArrayBuffer(4);
  return [
    b.constructor.name,
    b.growable,
    b.byteLength,
    Object.prototype.toString.call(b)
  ];
});
show("view statics", () => [
  Float32Array.from([1.5, 2]),
  Int8Array.of(200),
  Uint8Array[Symbol.species] === Uint8Array,
  ArrayBuffer[Symbol.species] === ArrayBuffer
]);
show("view subclass", () => {
  class P extends Uint8Array {
    sum() {
      return this.reduce((a, b) => a + b, 0);
    }
  }
  const p = P.from([4, 5]);
  return [p.sum(), p.map((x) => x) instanceof P, p.constructor.name, p.slice(1).sum()];
});
show("view extra", () => {
  Uint8Array.prototype.first = function () {
    return this[0];
  };
  const r = any(bytes).first();
  delete Uint8Array.prototype.first;
  return r + typeof any(bytes).first;
});
show(
  "view replaced",
  () =>
    replaced(
      Object.getPrototypeOf(Uint8Array.prototype),
      "join",
      () => "mine",
      () => any(bytes).join("-")
    ) + any(bytes).join("-")
);
show("error constructors", () => [
  Object.getPrototypeOf(TypeError) === Error,
  Object.getPrototypeOf(Error) === Function.prototype,
  Object.getPrototypeOf(RangeError) === Error
]);

show("promise", () => [
  any(Promise.resolve(1)).constructor === Promise,
  Object.getPrototypeOf(any(Promise.resolve(1))) === Promise.prototype,
  Object.prototype.toString.call(Promise.resolve(1)),
  d(Promise.prototype, "then")
]);
show("plain texts", () => [
  any(5).toString(),
  any("s").toString(),
  any(true).toString(),
  any([1, 2]).toString(),
  any({}).toString(),
  any(5n).toString(),
  any(Symbol("q")).toString(),
  any(new Error("e")).toString()
]);

// Replaced methods, each put back: the browser runner calls some of them itself.
function replaced(owner, key, method, run) {
  const kept = owner[key];
  owner[key] = method;
  const seen = run();
  owner[key] = kept;
  return seen;
}
const pair = [[1, 2]];
show("replaced push", () => {
  const a = any([]);
  return (
    replaced(
      Array.prototype,
      "push",
      () => "p",
      () => a.push(2)
    ) + a.length
  );
});
show("replaced get", () => {
  const m = new Map(pair);
  return replaced(
    Map.prototype,
    "get",
    () => "fake",
    () => m.get(1)
  );
});
show("replaced set", () =>
  replaced(
    Map.prototype,
    "set",
    function () {
      return this;
    },
    () => new Map(pair).size
  )
);
show("replaced map", () =>
  replaced(
    Array.prototype,
    "map",
    () => "mine",
    () => any(list).map((x) => x)
  )
);
show("deleted", () => {
  const kept = Array.prototype.join;
  delete Array.prototype.join;
  try {
    return any(list).join();
  } finally {
    Array.prototype.join = kept;
  }
});
