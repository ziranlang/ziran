// The members of the global object as the standard has them.
const t = (n, f) => {
  let r;
  try {
    r = f();
    r = typeof r === "string" ? r : (JSON.stringify(r) ?? String(r));
  } catch (e) {
    r = e.name + (e.message === "mine" ? " of the program" : "");
  }
  console.log(n, r);
};
for (const n of [
  "Int8Array",
  "BigInt64Array",
  "DataView",
  "ArrayBuffer",
  "Map",
  "Array"
])
  t("g " + n, () => {
    const p = Object.getOwnPropertyDescriptor(globalThis, n);
    return [p.writable, p.enumerable, p.configurable];
  });
function check(n) {
  const o = globalThis;
  const d = Object.getOwnPropertyDescriptor(o, n);
  delete o[n];
  const r = !Object.hasOwn(o, n);
  Object.defineProperty(o, n, d);
  return [d.enumerable, r].join();
}
for (const n of [
  "Int8Array",
  "BigInt64Array",
  "DataView",
  "ArrayBuffer",
  "Map",
  "Array",
  "Promise",
  "Math",
  "JSON",
  "Uint8Array",
  "BigUint64Array",
  "Symbol",
  "Date"
])
  t("g " + n, () => check(n));
t("acc", () => {
  let n = 5;
  Object.defineProperty(globalThis, "acc", {
    get() {
      return [n, this === globalThis].join();
    },
    set(v) {
      n = v;
    },
    configurable: true
  });
  globalThis.acc = 7;
  const d = Object.getOwnPropertyDescriptor(globalThis, "acc");
  const r = [
    globalThis.acc,
    typeof d.get,
    d.enumerable,
    "acc" in globalThis,
    Object.keys(globalThis).includes("acc")
  ].join();
  return [r, delete globalThis.acc, "acc" in globalThis].join();
});
t("acc2", () => {
  Object.defineProperty(globalThis, "ro", { get: () => 1 });
  try {
    globalThis.ro = 2;
  } catch (e) {
    return [e.name, globalThis.ro].join();
  }
});
t("back", () => {
  delete globalThis.Set;
  const a = typeof globalThis.Set;
  globalThis.Set = 4;
  return [a, globalThis.Set, Object.hasOwn(globalThis, "Set")].join();
});
t("poly", () => {
  globalThis.Foo = 1;
  return [
    Object.keys(globalThis).includes("Foo"),
    Object.keys(globalThis).includes("Map"),
    delete globalThis.Foo
  ].join();
});
// Bare names of sloppy code that only the global object has.
Function(
  "print",
  `
var out;
out = [];
(function () { u = 4; var got = u; u++; out.push(got, u, typeof u, globalThis.u, delete u, typeof u); })();
print("bare", out.join());
out = [];
(function () { try { nope; } catch (e) { out.push(e.name); } out.push(typeof nope); globalThis.p1 = 1; out.push(p1); p1 = 2; out.push(globalThis.p1); delete globalThis.p1; out.push(typeof p1); })();
print("bare", out.join());
out = [];
(function () { "use strict"; try { zz = 1; } catch (e) { out.push(e.name); } globalThis.zz = 1; zz = 5; out.push(zz); })();
print("bare", out.join());
out = [];
(function () { [m1, m2] = [1, 2]; out.push(m1 + m2); for (k of [7]); out.push(k); })();
print("bare", out.join());
out = [];
(function () { with ({ a: 1 }) { a = 2; b9 = 3; } out.push(b9); })();
print("bare", out.join());
`
)(console.log);
// The script of an indirect eval is sloppy and has the global object as its this.
globalThis.seen = [];
(0, eval)(
  "seen.push(this === globalThis, (() => this === globalThis)()); function own() { return typeof this; } seen.push(own(), own.call(1));"
);
(0, eval)(
  "'use strict'; function strict() { return typeof this; } seen.push(this === globalThis, strict());"
);
console.log("script", globalThis.seen.join());
// A symbol is a key of the global object like any other.
const mark = Symbol("mark");
globalThis[mark] = 1;
console.log(
  "symbol",
  mark in globalThis,
  Reflect.set(globalThis, mark, 2),
  Reflect.get(globalThis, mark),
  Object.hasOwn(globalThis, mark),
  JSON.stringify(Object.getOwnPropertyDescriptor(globalThis, mark)),
  Reflect.ownKeys(globalThis).includes(mark),
  delete globalThis[mark],
  mark in globalThis
);
// The variables and functions of a script are properties of the global object.
function script(name, source) {
  try {
    console.log(name, String((0, eval)(source)));
  } catch (error) {
    console.log(name, error.name);
  }
}
script(
  "var",
  'var vA = 1; vA += 2; vA++; globalThis.vA + typeof vA + JSON.stringify(Object.getOwnPropertyDescriptor(globalThis, "vA"))'
);
script("function", "fB() + globalThis.fB(); function fB() { return 2; }");
script("later", "vA + fB()");
script("early", 'typeof vC + typeof globalThis.vC + ("vC" in globalThis); var vC;');
script("delete", "delete vA + typeof vA + delete this");
script("deleted", "vA");
script("inner", "var vE = 5; (function () { vE = vE * 2; return () => vE; })()()");
script(
  "loop",
  "for (var vF in { a: 1, b: 2 }); for (var vG of [3, 4]); vF + globalThis.vG"
);
script(
  "pattern",
  "var { p: vH, ...vI } = { p: 1, q: 2 }; [vH] = [9]; vH + JSON.stringify(vI)"
);
script("both", "var fJ = 3; function fJ() {} fJ");
script("block", "{ function fM() { return 1; } } fM() + globalThis.fM()");
script("eval", 'eval("var vN = 4"); vN + typeof globalThis.vN');
script("strict", '"use strict"; var vL = 1; typeof globalThis.vL + vL');
script("let", "let vO = 1; const vP = 2; vO + vP + typeof globalThis.vO");
Object.defineProperty(globalThis, "fixed", { value: 1 });
script("refused", "var vQ = 1; function fixed() {}");
script("absent", "typeof vQ");
script("kept", "var fixed = 3; fixed");
