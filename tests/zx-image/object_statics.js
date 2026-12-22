const o = { a: 1 };
console.log(Object.keys(o), Object.getPrototypeOf(o) === Object.prototype, Object.isFrozen(Object.freeze({})));
// ---
const k = Object.keys;
console.log(k({ a: 1 }), k.name, k.length);
// ---
console.log(Object.getPrototypeOf.name, Object.defineProperty.length, Object.groupBy.length);
// ---
const O = Object;
console.log(O.keys({ b: 2 }), Object.getOwnPropertyNames(Object).includes("keys"), O.entries.name);
// ---
console.log(Object.keys, Object.assign);
// ---
console.log([{ a: 1 }, { b: 2 }].map(Object.keys));
// ---
Object.keys = () => ["x"];
console.log(Object.keys({}));
// ---
console.log(Object.getOwnPropertyDescriptor(Object, "keys"), Object.getOwnPropertyDescriptor(Object.values, "name"));
// ---
const names = ["assign", "create", "defineProperties", "defineProperty", "entries", "freeze",
  "getOwnPropertyDescriptor", "getOwnPropertyDescriptors", "getOwnPropertyNames",
  "getOwnPropertySymbols", "getPrototypeOf", "groupBy", "isExtensible", "isFrozen", "isSealed",
  "keys", "preventExtensions", "seal", "setPrototypeOf", "values"];
console.log(names.map((name) => `${Object[name].name}/${Object[name].length}`).join(" "));
// ---
console.log(Object.keys({ a: 1 }).length, Object.values({ b: 2 })[0] + 1);
// ---
function patch() {
  Object.keys = () => ["patched"];
}
console.log(Object.keys({ a: 1 }));
patch();
console.log(Object.keys({ a: 1 }), Object.values({ b: 2 }));
