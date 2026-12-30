// The global object gives the values that the program itself uses, also in a page.
const names = [
  "Array",
  "ArrayBuffer",
  "Atomics",
  "BigInt",
  "Boolean",
  "DataView",
  "Date",
  "FinalizationRegistry",
  "Float32Array",
  "Intl",
  "Iterator",
  "JSON",
  "Map",
  "Math",
  "Number",
  "Object",
  "Promise",
  "Proxy",
  "Reflect",
  "RegExp",
  "Set",
  "String",
  "Uint8Array",
  "WeakMap",
  "WeakRef",
  "WeakSet",
  "decodeURI",
  "decodeURIComponent",
  "encodeURI",
  "escape",
  "isFinite",
  "isNaN",
  "parseFloat",
  "parseInt",
  "unescape",
  "Error",
  "TypeError",
  "Function",
  "AggregateError",
  "NaN",
  "Infinity",
  "undefined"
];
const own = {
  Array,
  ArrayBuffer,
  Atomics,
  BigInt,
  BigInt64Array,
  Boolean,
  DataView,
  Date,
  FinalizationRegistry,
  Float16Array,
  Float32Array,
  Intl,
  Iterator,
  JSON,
  Map,
  Math,
  Number,
  Object,
  Promise,
  Proxy,
  Reflect,
  RegExp,
  Set,
  String,
  Uint8Array,
  WeakMap,
  WeakRef,
  WeakSet,
  decodeURI,
  decodeURIComponent,
  encodeURI,
  escape,
  isFinite,
  isNaN,
  parseFloat,
  parseInt,
  unescape,
  Error,
  TypeError,
  Function,
  AggregateError
};
let bad = "";
for (const n of names) {
  const d = Object.getOwnPropertyDescriptor(globalThis, n);
  if (!d || (n in own && d.value !== own[n]) || (globalThis[n] !== own[n] && n in own))
    bad += n + (d ? "" : "(none)") + " ";
}
console.log("bad:", bad);
(function (global) {
  "use strict";
  console.log(
    typeof global.Reflect,
    typeof global.Float16Array,
    typeof global.Object,
    typeof global.WeakMap,
    global === globalThis
  );
  const { Float32Array, Object, Reflect, WeakMap } = global;
  console.log(typeof Reflect, Reflect === null, typeof Object);
  const { apply: a } = Reflect;
  console.log(typeof a);
})(globalThis);
console.log(
  Number.isNaN.length,
  Number.isNaN.name,
  Number.isInteger.length,
  Number.isFinite(3),
  [1, NaN].map(Number.isNaN).join()
);
const a = isNaN,
  b = isNaN;
const d = Object.getOwnPropertyDescriptor(globalThis, "isNaN");
console.log(
  a === b,
  d.value === a,
  globalThis["is" + "NaN"] === a,
  globalThis.isNaN === a,
  d.value === globalThis["is" + "NaN"],
  d.value.name,
  a.name
);
const g = Object.getOwnPropertyDescriptor(globalThis, "decodeURI");
console.log(
  g.value === decodeURI,
  globalThis["decode" + "URI"] === decodeURI,
  globalThis.decodeURI === decodeURI,
  g.value === globalThis["decode" + "URI"]
);
// Reading and writing through a proxy runs no other traps.
const log = [];
const h = new Proxy(
  {},
  {
    get: (t, k) => {
      if (k === "set")
        return (t, p, v, r) => {
          log.push("set " + String(p));
          return true;
        };
      return (...a) => {
        log.push(k);
        return Reflect[k](...a);
      };
    }
  }
);
const p = new Proxy({}, h);
const r = Object.create(p);
console.log(log.join());
log.length = 0;
r["__pro" + "to__"] = {};
console.log(log.join());
log.length = 0;
r.x = 1;
console.log(log.join());
log.length = 0;
const s = p;
s.y;
console.log(log.join());
log.length = 0;
r.z;
console.log(log.join());
// A function of the window is one value, however often a program reads it.
const page = globalThis;
console.log(
  ["eval", "alert", "fetch", "setTimeout"]
    .map((name) => page[name] === page[name])
    .join(),
  Object.getOwnPropertyDescriptor(page, "alert").value === page.alert
);
