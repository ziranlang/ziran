// The built-ins that compiled code answers itself, with unusual arguments.
const odd = [0, -0, 1, 65, 127, 128, 255, 65535, 65536, 65601, -1, -0.5, 0.9, 64.99, 127.5, NaN,
  Infinity, -Infinity, 1e300, "66", "", "x", null, undefined, true, false, [67], {}, 5n,
  { valueOf() { return 68; } }, { toString() { return "69"; }, valueOf: null }];
const show = (f) => { try { const v = f(); return typeof v + " " + JSON.stringify(v) + (Object.is(v, -0) ? " -0" : ""); }
  catch (error) { return error.name; } };
function code(x) { return String.fromCharCode(x); }
function number(x) { return Number(x); }
function text(x) { return String(x); }
function template(x) { return `${x}!`; }
for (let round = 0; round < 3; round++) {
  for (const x of odd) {
    console.log([code, number, text, template].map((f) => show(() => f(x))).join(" | "));
  }
}
for (const f of [code, number, text, template]) console.log(show(() => f(Symbol("s"))));
console.log(text(Symbol("s")), text(Symbol()));
function rest(x, y) { return x % y; }
const sides = [0, -0, 1, 2, 3, 7, 26, -7, 0.5, -0.5, 5.5, 4294967295, 4294967296, 4294967297,
  9007199254740991, 1e300, 5e-324, NaN, Infinity, -Infinity, "9", "a", null, true];
for (const x of sides) console.log(sides.map((y) => { const v = rest(x, y); return Object.is(v, -0) ? "-0" : v; }).join(" "));
console.log(show(() => rest(7n, 4n)), show(() => rest(7n, 4)));
let order = "";
function noted(x) { order += x; return x; }
function nested(x) { return String.fromCharCode(Number(String(noted(x)))) + String(Number(noted(x)) + 1); }
console.log(nested(70), nested("71"), order);
let sum = 0;
for (let i = 0; i < 100000; i++) sum = (sum + (i * 7) % 13 + i % 1.5) % 100003;
console.log(sum);
