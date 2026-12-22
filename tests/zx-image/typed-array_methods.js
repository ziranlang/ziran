import { changed } from "./typed-array_other.js";
// Typed array methods with plain and converted operands, on every format, on
// subclasses, on other receivers and on buffers that shrink during a call.
const text = (v) => {
  if (ArrayBuffer.isView(v) && !(v instanceof DataView)) return v.constructor.name + "(" + v.join() + ")";
  if (Array.isArray(v)) return "[" + v.map(text).join() + "]";
  return typeof v === "bigint" ? v + "n" : Object.is(v, -0) ? "-0" : typeof v === "string" ? JSON.stringify(v) : String(v);
};
const show = (f) => { try { console.log(text(f())); } catch (e) { console.log(e.name); } };
const obj = { valueOf: () => 1 }, bytes = () => new Uint8Array([5, 1, 4, 2]);
for (const i of [0, 1, -2, 9, -9, NaN, 1.7, undefined, null, "1", true, obj]) {
  show(() => [bytes().at(i), bytes().slice(i), bytes().slice(1, i), bytes().subarray(i), bytes().subarray(1, i), bytes().indexOf(4, i), bytes().lastIndexOf(4, i), bytes().includes(4, i)]);
  show(() => [bytes().fill(9, i), bytes().fill(9, 1, i), bytes().fill(i), bytes().copyWithin(i, 1), bytes().copyWithin(0, i), bytes().copyWithin(0, 1, i)]);
  show(() => bytes().with(i, 7)); show(() => bytes().with(1, i)); show(() => bytes().join(i)); show(() => { const v = bytes(); v.set([8], i); return v; });
}
for (const Type of [Int8Array, Uint8Array, Uint8ClampedArray, Int16Array, Uint16Array, Int32Array, Uint32Array, Float32Array, Float64Array]) {
  const make = () => new Type([3, 300, -1, 2.5, 0]);
  show(() => [make(), make().map((x) => x * 2), make().filter((x) => x > 1), make().sort(), make().toSorted((a, b) => b - a), make().toReversed(), make().reverse(), make().with(0, "7"), make().toString()]);
  show(() => [make().reduce((a, b) => a + b), make().reduceRight((a, b) => a + "" + b, ""), make().find((x) => x < 3), make().findLast((x) => x < 3), make().findIndex((x) => x === 0), make().findLastIndex((x) => x > 0), make().every((x) => x < 1), make().some((x) => x === 3)]);
}
const big = () => new BigInt64Array([3n, -1n, 2n]);
show(() => [big().sort(), big().map((x) => x * 2n), big().fill(9n, 1), big().with(0, 5n), big().indexOf(2n), big().includes(2), big().join("/")]);
show(() => big().fill(1)); show(() => big().map(() => 1)); show(() => big().set([1])); show(() => big().set(["7"])); show(() => { const v = big(); v.set(["7", 8n], 1); return v; });
show(() => new Float64Array([3, NaN, -0, 0, 1, -Infinity]).sort()); show(() => Object.is(new Float64Array([0, -0]).sort()[0], -0)); show(() => new Float64Array([NaN]).includes(NaN)); show(() => new Float64Array([NaN]).indexOf(NaN));
for (const source of [[1, 2], new Int16Array([257, 2]), { length: 2, 0: "3", 1: null }, "45", 7, null, undefined, { length: 9 }, [1, , 3], Object.freeze([6])]) show(() => { const v = bytes(); return [v.set(source), v]; });
show(() => { const v = bytes(); v.set(v.subarray(0, 3), 1); return v; }); show(() => bytes().set([1], -1)); show(() => bytes().set([1, 2, 3, 4, 5])); show(() => bytes().set([], 5));
show(() => { const seen = []; bytes().forEach(function (x, i, v) { seen.push(x, i, this.k, v.length); }, { k: "k" }); return seen; });
show(() => [...bytes().entries()].join("|")); show(() => [...bytes().keys(), ...bytes().values(), ...bytes()]); show(() => { let n = 0; for (const x of bytes()) n += x; return n; });
show(() => bytes().toLocaleString()); show(() => new Float64Array([1234.5, 2]).toLocaleString("de-DE")); show(() => "" + bytes() + `${new Int8Array(2)}`);
class Pair extends Uint8Array { total() { return this.reduce((a, b) => a + b, 0); } get [Symbol.toStringTag]() { return "Pair"; } }
show(() => ["slice", "subarray", "map", "filter", "toSorted", "toReversed", "with"].map((n) => { const r = new Pair([3, 1, 2])[n](n === "map" || n === "filter" ? (x) => x > 1 : n === "toSorted" ? undefined : 0, n === "with" ? 9 : undefined); return n + (r instanceof Pair) + r; }));
show(() => new Pair([1, 2]).map((x) => x * 2).total()); class Plain extends Uint8Array { static get [Symbol.species]() { return Uint16Array; } } show(() => new Plain([1, 2]).map((x) => x * 300));
class Short extends Uint8Array { static get [Symbol.species]() { return function () { return new Uint8Array(1); }; } } show(() => new Short([1, 2]).map((x) => x)); show(() => { const v = bytes(); v.constructor = { [Symbol.species]: BigInt64Array }; return v.slice(); });
show(() => { const v = bytes(); v.constructor = undefined; return v.slice(2).length; }); show(() => { const v = bytes(); v.constructor = 5; return v.slice(2); });
const base = Object.getPrototypeOf(Uint8Array).prototype;
for (const name of ["at", "slice", "map", "keys", "sort", "join", "fill", "set", "subarray", "toLocaleString", "includes"]) { show(() => [base[name].length, base[name].name, typeof bytes()[name], bytes()[name] === base[name], Object.hasOwn(base, name)]); show(() => base[name].call([1, 2], 0)); show(() => base[name].call(null)); }
show(() => base[Symbol.iterator] === base.values); show(() => bytes().map(5)); show(() => bytes().reduce(5)); show(() => new Uint8Array(0).reduce((a) => a)); show(() => bytes().sort(5)); show(() => bytes().nothing); show(() => bytes().nothing());
show(() => { const v = bytes(); v.map = () => "own"; return v.map(); }); show(() => { const v = bytes(), name = ["sl", "ice"].join(""); return v[name]("1"); }); show(() => { const { at } = bytes(); return at(0); });
show(() => { Uint8Array.prototype.at = () => "replaced"; const r = bytes().at(0); delete Uint8Array.prototype.at; return [r, bytes().at(0)]; });
show(() => Array.prototype.map.call(bytes(), (x) => x * 100)); show(() => Array.prototype.slice.call(bytes(), 1)); show(() => [].concat(bytes()).length); show(() => Array.from(bytes(), (x) => x + 1)); show(() => new Set(bytes()).size);
show(() => changed(new Uint8Array([3, 1, 2]))); const like = { length: 2, 0: 5, 1: "6" }, each = { [Symbol.iterator]: () => [7, 8][Symbol.iterator]() };
for (const source of [like, each, new Set([1, 2]), (function* () { yield 3; })(), (function () { return arguments; })(4, 5), new Map([[1, 2]]).keys(), "3", { length: -1 }, { length: "x" }]) show(() => new Uint8Array(source)); show(() => new Pair(like).total()); show(() => new BigInt64Array(like)); show(() => new Uint8Array({ [Symbol.iterator]: 5 }));
show(() => { const buffer = new ArrayBuffer(4, { maxByteLength: 8 }), v = new Uint8Array(buffer); v.set([4, 3, 2, 1]); return [v.map((x, i) => { if (!i) buffer.resize(2); return x; }).length, v.length, v.sort()]; });
show(() => { const buffer = new ArrayBuffer(4), v = new Uint8Array(buffer); structuredClone(buffer, { transfer: [buffer] }); return v.at(0); });
