// Which functions have a prototype, and its shape.
function plain() {}
function* gen() {}
async function asy() {}
async function* agen() {}
class Klass { method() {} }
const arrow = () => 1;
const object = { method() {}, get g() { return 1; } };
const bound = plain.bind(null);
const show = (name, fn) => {
  const p = fn.prototype;
  console.log(name, typeof p, p === undefined ? "-" : Object.getOwnPropertyNames(p).join(","),
              p !== undefined && p.constructor === fn);
};
show("plain", plain);
show("gen", gen);
show("asy", asy);
show("agen", agen);
show("Klass", Klass);
show("method", Klass.prototype.method);
show("arrow", arrow);
show("objmethod", object.method);
show("bound", bound);
// ---
// Own keys in the order Node gives, before and after the first read.
function f(a, b) {}
console.log(Object.getOwnPropertyNames(f).join(","));
f.extra = 1;
console.log(Object.getOwnPropertyNames(f).join(","));
console.log(Reflect.ownKeys(function* g() {}).join(","));
console.log(Reflect.ownKeys(class C {}).join(","));
console.log(Reflect.ownKeys(class D { static s = 1; }).join(","));
console.log(Reflect.ownKeys(() => 1).join(","));
console.log(Reflect.ownKeys(f.bind(null)).join(","));
console.log(Reflect.ownKeys(async function a() {}).join(","));
// ---
// The descriptor and the "in" and hasOwn checks before any read.
function h() {}
console.log(JSON.stringify(Object.getOwnPropertyDescriptor(h, "prototype"), (k, v) => k === "value" ? typeof v : v));
function i() {}
console.log("prototype" in i, Object.hasOwn(i, "prototype"), i.hasOwnProperty("prototype"));
function* j() {}
console.log(JSON.stringify(Object.getOwnPropertyDescriptor(j, "prototype"), (k, v) => k === "value" ? typeof v : v));
console.log("prototype" in (() => 1), "prototype" in (async () => 1));
// ---
// Assignment, definition and deletion before the first read.
function a() {}
a.prototype = 5;
console.log(a.prototype);
function b() {}
try { delete b.prototype; } catch (e) { console.log(e.constructor.name); }
console.log(Reflect.deleteProperty(b, "prototype"), b.prototype !== undefined, Object.hasOwn(b, "prototype"));
function c() {}
Object.defineProperty(c, "prototype", { value: 7 });
console.log(c.prototype, JSON.stringify(Object.getOwnPropertyDescriptor(c, "prototype")));
function d() {}
try { Object.defineProperty(d, "prototype", { get() { return 1; } }); } catch (e) { console.log(e.constructor.name); }
// ---
// One prototype per closure, kept once made.
const make = () => function () {};
const x = make(), y = make();
console.log(x.prototype === x.prototype, x.prototype !== y.prototype);
const p = x.prototype;
p.tag = "kept";
console.log(x.prototype.tag, Object.keys(x.prototype).join(","));
// ---
// Frozen, sealed and non-extensible closures still have it.
function fr() {}
Object.freeze(fr);
console.log(typeof fr.prototype, Object.isFrozen(fr), JSON.stringify(Object.getOwnPropertyDescriptor(fr, "prototype"), (k, v) => k === "value" ? typeof v : v));
function se() {}
Object.seal(se);
console.log(typeof se.prototype, Object.getOwnPropertyDescriptor(se, "prototype").writable);
function pe() {}
Object.preventExtensions(pe);
console.log(typeof pe.prototype, Object.isExtensible(pe));
// ---
// new and instanceof use it.
function Point(x) { this.x = x; }
const q = new Point(3);
console.log(q.x, q instanceof Point, Object.getPrototypeOf(q) === Point.prototype, q.constructor === Point);
function Late() {}
Late.prototype = { kind: "late" };
const l = new Late();
console.log(l.kind, l instanceof Late, l.constructor === Object);
function Untouched() {}
console.log({} instanceof Untouched, new Untouched() instanceof Untouched);
// ---
// Generators: the prototype's parent is the shared generator prototype.
function* g1() { yield 1; }
const it = g1();
console.log(Object.getPrototypeOf(it) === g1.prototype, it.next().value);
console.log(Object.getPrototypeOf(g1.prototype) === Object.getPrototypeOf(function* () {}).prototype);
console.log(Object.hasOwn(g1.prototype, "constructor"), typeof it[Symbol.iterator]);
async function* ag() {}
console.log(Object.getPrototypeOf(ag.prototype) === Object.getPrototypeOf(async function* () {}).prototype);
// ---
// The prototype's constructor is writable and configurable, not enumerable.
function k() {}
console.log(JSON.stringify(Object.getOwnPropertyDescriptor(k.prototype, "constructor"), (key, v) => key === "value" ? typeof v : v));
console.log(Object.keys(k.prototype).length, JSON.stringify(k.prototype));
for (const key in k) console.log("enumerable", key);
console.log("done");
