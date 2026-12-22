// Documents of every shape and size, with and without an indent, compared with Node.
import { print } from "ziran";

let seed = 7; const rnd = (n) => (seed = (seed * 1103515245 + 12345) % 2147483648, Math.floor(seed / 2147483648 * n));
const hash = (s) => { let h = 7; for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) % 1000000007; return h; };
const bits = ["a", "row ", "\n", "\"", "\\", "ü", "€", "\u{1F600}", "\ud800", "\udc00", "\0", "\u001f", "\u2028", "x".repeat(300), "é".repeat(200), "\ufffd", "\t"];
const text = () => { let s = ""; for (let k = rnd(6); k >= 0; k--) s += bits[rnd(bits.length)]; return s; };
const val = (d) => { const k = rnd(d > 0 ? 12 : 8); if (k === 0) return rnd(100000) - 50000; if (k === 1) return rnd(1000000) / 7; if (k === 2) return null; if (k === 3) return rnd(2) === 0; if (k === 4) return [undefined, NaN, -0, 1e21, 1e-7, Infinity, 5e-324, 123456789012][rnd(8)]; if (k < 8) return text(); if (k < 10) { const a = []; for (let i = rnd(6); i > 0; i--) a.push(val(d - 1)); return a; } const o = {}; for (let i = rnd(6); i > 0; i--) o[rnd(3) ? "k" + rnd(20) : text()] = val(d - 1); return o; };
const gaps = [undefined, 0, 1, 3, 10, 20, "\t", "--", "é€", "\ud800", "1234567890123", "\u{1F600}\u{1F600}\u{1F600}\u{1F600}\u{1F600}"];

export function main() {
  for (let i = 0; i < 1500; i++) { const v = val(5), g = gaps[rnd(gaps.length)]; const s = JSON.stringify(v, null, g); const p = JSON.stringify(v); print(i, s === undefined ? "none" : s.length + " " + hash(s), p === undefined ? "none" : hash(JSON.stringify(JSON.parse(p)))); }
  const list = []; for (let i = 0; i < 3000; i++) list.push(text()); for (const g of gaps) { const s = JSON.stringify({ list }, null, g); print(s.length, hash(s)); }
  const base = "y".repeat(16370); for (let i = 0; i < 40; i++) { const s = JSON.stringify([base + "z".repeat(i), "q\ud800", "\"é".repeat(i)], null, i % 3); print(s.length, hash(s)); }
  const long = "w\n".repeat(9000); print(hash(JSON.stringify([long, long + "\ud800", { [long]: 1 }], null, "\ud800")));
  const order = []; print(JSON.stringify({ get b() { order.push("b"); return 1; }, a: { toJSON(k) { order.push("toJSON " + k); return [k]; } }, c: new Date(0), d: new Number(3), e: new String("s"), f: Object(false), g: () => 1, h: Symbol("x"), 5: 1, 1: 2 }, (k, v) => { order.push("r " + k); return k === "e" ? undefined : v; }, 2), order.join());
  let inner; print(JSON.stringify({ list: list.slice(0, 900), n: { toJSON() { inner = JSON.stringify(list.slice(0, 1000)); return inner.length; } }, m: list.slice(0, 500) }).length, hash(inner));
  for (const bad of [() => JSON.stringify({ list, get x() { throw new Error("stop"); } }), () => { const o = { list }; o.o = o; JSON.stringify(o); }, () => JSON.stringify([1n])]) try { bad(); } catch (e) { print(e.constructor.name); }
  print(JSON.stringify([1, { a: [2] }], ["a"], "~").length, JSON.stringify(JSON.rawJSON ? [JSON.rawJSON("1e1000")] : 0, null, 1));
}
