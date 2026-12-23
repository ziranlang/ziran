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
