// Array methods with plain and converted operands, on lists that only look like
// arrays, on subclasses and proxies, and with changes during iteration.
const text = (v) => {
  if (Array.isArray(v)) { const out = []; for (let i = 0; i < v.length; i++) out.push(i in v ? text(v[i]) : "hole"); return "[" + out.join() + "]"; }
  if (v && typeof v === "object" && !(v instanceof String)) return "{" + Object.keys(v).map((k) => k + ":" + text(v[k])).join() + "}";
  return Object.is(v, -0) ? "-0" : typeof v === "string" ? JSON.stringify(v) : String(v);
};
const show = (f) => { try { console.log(text(f())); } catch (e) { console.log(e.name); } };
const like = () => ({ length: 3, 0: "a", 2: "c" }), holes = () => [1, , 3, undefined, NaN], obj = { valueOf: () => 1, toString: () => "+" };
for (const i of [0, 1, -2, 9, -9, NaN, 1.7, undefined, null, "1", true, obj, [2]]) {
  show(() => [holes().at(i), holes().slice(i), holes().slice(1, i), holes().indexOf(3, i), holes().lastIndexOf(3, i), holes().includes(undefined, i)]);
  show(() => { const a = holes(); return [a.splice(i, 1, "x", "y"), a, a.splice(1, i), a, a.fill(0, i), a.fill(5, 1, i), a.copyWithin(i, 1), a.copyWithin(0, i, 4)]; });
  show(() => [holes().toSpliced(i, 1, 7), holes().toSpliced(0, i), [1, [2, [3, [4]]]].flat(i)]); show(() => holes().with(i, 6)); show(() => holes().join(i));
}
for (const list of [holes, like, () => "xyz", () => 5, () => null, () => ({ length: "2", 0: 3, 1: 1 }), () => ({ length: -1 })]) {
  for (const name of ["at", "slice", "includes", "indexOf", "flat", "concat", "toReversed", "toSorted", "toSpliced", "pop", "shift", "reverse", "sort", "join", "toString"]) show(() => { const l = list(); return [Array.prototype[name].call(l), l]; });
  for (const name of ["push", "unshift", "fill", "with"]) show(() => { const l = list(); return [Array.prototype[name].call(l, 0, 8), l]; });
  for (const name of ["find", "findLast", "findIndex", "findLastIndex", "every", "some", "filter", "forEach", "map", "flatMap"]) show(() => { const seen = []; return [Array.prototype[name].call(list(), function (x, i, l) { seen.push([x, i, this.k, typeof l]); return i === 1; }, { k: 1 }), seen]; });
  for (const name of ["reduce", "reduceRight"]) { show(() => Array.prototype[name].call(list(), (a, b, i) => a + "" + b + i)); show(() => Array.prototype[name].call(list(), (a, b) => a + b, "s")); }
  show(() => [...Array.prototype.keys.call(list())]); show(() => [...Array.prototype.entries.call(list())]);
}
for (const f of [undefined, null, 1, {}, "x"]) for (const name of ["map", "find", "forEach", "reduce", "flatMap", "sort", "toSorted"]) show(() => [2, 1][name](f));
class List extends Array { total() { return this.reduce((a, b) => a + b, 0); } }
const list = List.from([3, 1, 2]);
show(() => ["slice", "filter", "map", "flatMap", "flat", "concat", "splice", "toSorted", "toReversed", "with"].map((n) => { const r = List.from(list)[n](n === "slice" || n === "splice" || n === "with" ? 0 : n === "toSorted" ? undefined : (x) => x); return n + (r instanceof List) + (r.constructor === List); }));
show(() => list.map((x) => x * 2).total()); show(() => { list.push(4); return [list.length, list.total(), list.pop(), list.sort(), list.join("")]; });
class Plain extends Array { static get [Symbol.species]() { return Array; } } show(() => new Plain(1, 2).map((x) => x) instanceof Plain);
show(() => { const a = [1, 2]; a.constructor = { [Symbol.species]: function (n) { this.n = n; } }; return a.map((x) => x); });
show(() => { const a = [1, 2]; a.constructor = 5; return a.slice(); }); show(() => { const a = [1, 2]; a.constructor = undefined; return a.slice(1); });
const watched = new Proxy([3, 1, 2], {}); for (const name of ["slice", "concat", "flat", "toSorted", "sort", "reverse", "pop", "shift", "keys"]) show(() => [...watched[name]()].length ? [watched[name] === [][name], watched] : 0);
show(() => [0].concat(watched, [[1]], "x", { length: 1, 0: 5, [Symbol.isConcatSpreadable]: true })); show(() => { const a = [1]; a[Symbol.isConcatSpreadable] = false; return [].concat(a).length; });
show(() => { const a = [1, 2, 3], seen = []; a.forEach((x) => { seen.push(x); if (x < 3) a.push(x); if (x === 2) a.length = 2; }); return [seen, a]; });
show(() => { const a = [1, 2, 3]; return [a.map((x, i) => (i === 0 && a.pop(), x)), a.filter((x) => (a[1] = 9, x))]; });
show(() => { const a = [1, 2, 3], seen = []; for (const x of a) { seen.push(x); if (seen.length < 5) a.push(x * 2); } return seen; });
show(() => { const a = [3, 2, 1]; return [a.sort((x, y) => { a.length = 1; return x - y; }), a]; });
show(() => [5, 25, 100, undefined, , "b", null].sort()); show(() => [5, 25, 100].sort((a, b) => a - b)); show(() => [3, 1, 2].sort(() => NaN)); show(() => ["b", "a"].sort((a, b) => ({ valueOf: () => (a < b ? -1 : 1) })));
show(() => [{ k: 1, n: "a" }, { k: 0, n: "b" }, { k: 1, n: "c" }, { k: 0, n: "d" }].sort((a, b) => a.k - b.k).map((x) => x.n).join(""));
show(() => Object.freeze([1, 2]).push(3)); show(() => Object.freeze([2, 1]).sort()); show(() => Object.freeze([1]).slice()); show(() => { const a = Object.seal([1]); a.pop(); return a; });
show(() => { const a = [1]; Object.defineProperty(a, 1, { get: () => 7, enumerable: true, configurable: true }); return [a.map((x) => x), a.indexOf(7), a.concat(8), a.join()]; });
show(() => { const a = []; a[5] = 1; a.x = 2; return [a, a.length, a.reverse(), a.x, a.indexOf(undefined), a.includes(undefined), a.findIndex((x) => x === undefined)]; });
show(() => { const a = [1, [2]]; a.push(a); return [a.join(), String(a)]; }); show(() => { const a = [1, 2]; a.join = () => "own"; return `${a}|${a + ""}`; });
show(() => [1234.5, null, [2.5, undefined], "x"].toLocaleString("de-DE")); show(() => [].toLocaleString()); show(() => [{ toLocaleString: (...a) => a.length }].toLocaleString("en", {}));
show(() => { const f = [].slice; return f.call("wxyz", 2); }); show(() => [].concat.apply([1], [[2], [3, [4]]])); show(() => { const { map, push } = Array.prototype; const o = {}; push.call(o, 1, 2); return [map.call(o, (x) => x + 1), o]; });
show(() => (function () { return [Array.prototype.slice.call(arguments, 1), Array.prototype.shift.call(arguments), arguments.length]; })(1, 2, 3));
show(() => Object.getOwnPropertyNames(Array.prototype).sort().map((n) => typeof Array.prototype[n] === "function" ? n + Array.prototype[n].length + Array.prototype[n].name : n));
show(() => [Array.prototype[Symbol.iterator] === Array.prototype.values, [].map === Array.prototype.map, [].map === [1].map, Object.keys(Array.prototype).length]);
show(() => { const m = ["ma", "p"].join(""); return [1, 2][m]((x) => -x); }); show(() => [1, 2]?.["slice"](1)); show(() => [1].missing); show(() => [1].missing()); show(() => [3, 4].keys().next()); show(() => [..."ab"].entries().next().value);
const kept = Array.prototype.map; Array.prototype.map = function (f) { return ["own", ...kept.call(this, f)]; }; show(() => [1, 2].map((x) => x + 1)); Array.prototype.map = kept; show(() => [1, 2].map((x) => x + 1));
Array.prototype.last = function () { return this[this.length - 1]; }; show(() => [1, 2].last()); delete Array.prototype.last; show(() => [1].last()); const flat = Array.prototype.flat; delete Array.prototype.flat; show(() => [[1]].flat()); Array.prototype.flat = flat;
show(() => { const a = [1, 2]; a.slice = () => "mine"; return [a.slice(1), [1, 2].slice(1)]; }); show(() => Array.prototype.concat(1, [2])); show(() => new Array(3).fill(0).map((_, i) => i)); show(() => Array.from({ length: 2 }, (_, i) => i * 2)); show(() => Array(2).join("-"));
show(() => new Array(2 ** 32)); show(() => Array.prototype.push.call({ length: 2 ** 53 - 1 }, 1)); show(() => Array.prototype.toReversed.call({ length: 2 ** 32 })); show(() => ((a, ...r) => r.concat(a))(1, 2, 3)); show(() => `x`.split("").map((c) => c).concat(((s) => s)`a${1}b`).length); show(() => ((s) => s.push(1))`a`);
