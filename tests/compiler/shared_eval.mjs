/** The one eval function, one read of an iterator's next and the longest text. */
const alias = eval;
const holder = { eval };
console.log(alias === eval, holder.eval === globalThis.eval, [eval].indexOf(eval));
console.log(eval.prototype, alias("1 + 1"), holder.eval("(0, eval)('2 + 2')"));
console.log(eval?.("typeof reads"));

let reads = 0;
let steps = 0;
const iterator = {
  get next() {
    reads++;
    return () => ({ value: steps, done: steps++ > 1 });
  }
};
for (const step of { [Symbol.iterator]: () => iterator }) console.log("step", step);
console.log(reads);

const long = "1".repeat(1 << 20);
for (const grow of [
  () => new Array(600).fill(long).join(),
  () => long.replaceAll("1", long)
])
  try {
    console.log(grow().length);
  } catch (error) {
    console.log(error.name, error.message.toLowerCase());
  }
