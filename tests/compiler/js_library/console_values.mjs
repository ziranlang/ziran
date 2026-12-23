class P {
  x = 1;
  #h = 2;
}
class Q extends P {}
class E1 extends Error {
  code = 5;
}
console.log(
  new P(),
  new Q(),
  Object.create(null),
  Object.create({ a: 1 }),
  [new P()],
  { p: { q: { r: { s: 1 } } } },
  { p: { q: { r: new P() } } }
);
console.log(
  new Date(0),
  [new Date(0)],
  new Date(NaN),
  /a\/b/gi,
  { r: /x/ },
  new Uint8Array([1, 2]),
  new Float32Array(2),
  new ArrayBuffer(3),
  new DataView(new ArrayBuffer(1))
);
console.log(
  Promise.resolve(5),
  new Promise(() => {}),
  new WeakMap(),
  new WeakSet(),
  Object(1),
  Object("ab"),
  Object(true),
  Object(Symbol("s")),
  Symbol("t"),
  function* () {},
  async () => {},
  class A extends P {},
  class {},
  Math,
  JSON
);
const f = () => {};
f.a = 1;
console.log(
  f,
  Object.assign([1, 2], { k: 1 }),
  Object.assign(new Map([[1, 2]]), { z: 1 }),
  Object.assign(/x/, { z: 1 }),
  Object.assign(new Date(0), { z: 2 })
);
class L extends Array {}
class M extends Map {}
console.log(
  L.from([1, 2]),
  new M([[1, 2]]),
  new (class extends Uint8Array {})(2),
  { [Symbol.toStringTag]: "Tag", a: 1 },
  new (class T {
    get [Symbol.toStringTag]() {
      return "U";
    }
  })()
);
const e = new Error("boom");
e.stack = "Error: boom\n    at here";
console.log(e, [e], { e });
const e2 = new E1("m");
e2.stack = "Error: m\n    at x";
console.log(e2);
const e3 = new TypeError("q");
e3.stack = undefined;
console.log(e3);
const e4 = new Error("c", { cause: "why" });
e4.stack = "Error: c";
console.log(e4);
console.log(
  (function () {
    return arguments;
  })(1, 2),
  new Proxy({ a: 1 }, {})
);
