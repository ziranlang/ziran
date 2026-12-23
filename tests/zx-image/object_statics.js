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
// ---
const t = (f) => { try { return f(); } catch (e) { return e.constructor.name; } };
const s = Symbol("s");
const o = { b: 1, 2: 2, a: 3, 1: 4, [s]: 5, get g() { return 6; } };
console.log(JSON.stringify(Object.groupBy([1, 2, 3, 4], (x, i) => (x % 2 ? "odd" + (i > 1) : "even"))));
console.log(JSON.stringify(Object.groupBy("aba", (x) => x)), Object.getPrototypeOf(Object.groupBy([], (x) => x)));
console.log(t(() => Object.groupBy(null, () => 1)), t(() => Object.groupBy([], 1)));
let closed = 0;
const it = { [Symbol.iterator]() { return { next: () => ({ value: 1, done: false }), return() { closed++; return {}; } }; } };
console.log(t(() => Object.groupBy(it, () => { throw new RangeError(); })), closed);
console.log(Object.getOwnPropertyNames(o).join(), Object.getOwnPropertySymbols(o).length, Object.getOwnPropertySymbols(o)[0] === s);
console.log(Object.getOwnPropertyNames("ab").join(), Object.getOwnPropertyNames([1, , 3]).join(), Object.getOwnPropertyNames(5).length);
console.log(t(() => Object.getOwnPropertyNames(null)), t(() => Object.getOwnPropertySymbols(undefined)));
const d = Object.getOwnPropertyDescriptors(o);
console.log(Object.keys(d).join(), d.a.value, d.g.set, typeof d.g.get, d[s].value, JSON.stringify(Object.getOwnPropertyDescriptors("x")));
const p = Object.defineProperties({}, { x: { value: 1 }, y: { get: () => 2, enumerable: true, configurable: true } });
console.log(p.x, p.y, Object.keys(p).join(), JSON.stringify(Object.getOwnPropertyDescriptor(p, "x")));
const q = {};
console.log(t(() => Object.defineProperties(q, { a: { value: 1 }, b: 5 })), Object.getOwnPropertyNames(q).length);
console.log(t(() => Object.defineProperties(p, { x: { value: 2 } })), t(() => Object.defineProperties(1, {})), t(() => Object.defineProperties({}, null)));
console.log(t(() => Object.defineProperties({}, { a: { get() {}, value: 1 } })), t(() => Object.defineProperties({}, { a: { get: 1 } })));
const e = Object.seal({ a: 1, b: 2 });
e.a = 5;
console.log(e.a, t(() => { "use strict"; delete e.a; }), t(() => { "use strict"; e.c = 1; }), Object.isSealed(e), Object.isFrozen(e), Object.isExtensible(e));
console.log(Object.isSealed({}), Object.isFrozen({}), Object.isFrozen(1), Object.isSealed("x"), Object.seal(3), Object.isFrozen(Object.freeze([1, 2])), Object.isSealed(Object.freeze([1])));
console.log(Object.isFrozen(Object.preventExtensions({})), Object.isSealed(Object.preventExtensions({ a: 1 })), Object.isSealed(Object.seal([1, 2])), Object.isFrozen(Object.seal([1])));
const f = (x) => x; f.k = 1;
console.log(Object.getOwnPropertyNames(f).sort().join(), Object.isSealed(Object.seal(f)), Object.getOwnPropertyNames(new Map()).length);
const log = [];
const pr = new Proxy({ a: 1 }, { ownKeys(t) { log.push("keys"); return Reflect.ownKeys(t); }, defineProperty(t, k, v) { log.push("define " + String(k) + JSON.stringify(v)); return Reflect.defineProperty(t, k, v); }, getOwnPropertyDescriptor(t, k) { log.push("own " + String(k)); return Reflect.getOwnPropertyDescriptor(t, k); }, preventExtensions(t) { log.push("prevent"); return Reflect.preventExtensions(t); }, isExtensible(t) { log.push("ext"); return Reflect.isExtensible(t); } });
Object.seal(pr); Object.isFrozen(pr); Object.isSealed(pr); Object.getOwnPropertyNames(pr); Object.getOwnPropertyDescriptors(pr);
console.log(log.join("|"));
const tag = ((x) => x)`a${1}b`;
console.log(Object.isFrozen(tag), Object.isSealed(tag.raw), Object.seal(tag) === tag);
