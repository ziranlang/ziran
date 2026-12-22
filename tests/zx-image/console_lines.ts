console.log(5);
// ---
console.log(-0, 0, NaN, Infinity, -Infinity, 1e21, 0.1 + 0.2, -1.5e-7);
// ---
console.log(true, false, null, undefined);
// ---
console.log("a", "b", 1, -0);
// ---
console.log(5n, -2n, 10n ** 20n);
// ---
console.log();
console.log("between");
console.log();
// ---
console.info(1);
console.debug("two", 2);
// ---
console.log("%s");
console.log("%d%%");
// ---
const n = -0;
console.log(n, `${n}`, String(n), n.toString());
// ---
function same(x: number) {
  return x;
}
console.log(same(-0), same(1));
// ---
const s = "abc";
console.log(s.length, s, s + 1);
// ---
let maybe = Math.random() < 2 ? undefined : 1;
console.log(maybe);
// ---
console.log("100%", 5);
// ---
console.log("%d apples", 5);
// ---
const format = "x%d";
console.log(format, 1);
// ---
console.log([1, 2], { a: 1 });
// ---
console.log(Symbol("a"));
// ---
console.log(1, [2]);
// ---
console.log(function named() {});
// ---
const write = console.log;
write("through a value", -0);
// ---
console.log = (...values: unknown[]) => console.info("replaced", ...values);
console.log(-0);
// ---
console.log("%j and %s", { a: [1, "b"] }, 2);
// ---
console.log("%j");
console.log("%j", 1 + 1, "%j");
