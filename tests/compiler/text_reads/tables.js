// Methods of Map and Set, remembered between calls, follow every change of their parents.
const counts = new Map();
const seen = new Set();
const other = new Map([["other", 1]]);
function count(words) {
  for (const word of words) {
    counts.set(word, (counts.get(word) ?? 0) + 1);
    seen.add(word);
  }
  return [...counts].join(" ") + " " + [...seen].join("");
}
const words = "a b a c a b".split(" ");
console.log(count(words), count(words));

const set = Map.prototype.set;
Map.prototype.set = function (key, value) {
  return set.call(this, key + "!", value);
};
console.log(count(words));
Map.prototype.set = set;
console.log(count(words));

// The method is read before its arguments run.
const late = new Map();
late.set("x", (Map.prototype.set = () => "replaced", 1));
console.log(late.get("x"), late.set("y", 2), late.size);
Map.prototype.set = set;

// A field of its own, and a getter on the parent.
other.get = (key) => "own " + key;
console.log(other.get("other"), counts.get("a"));
const get = Map.prototype.get;
Object.defineProperty(Map.prototype, "get", { configurable: true, get() { return () => this.size; } });
console.log(counts.get("a"), other.get("other"));
Object.defineProperty(Map.prototype, "get", { configurable: true, writable: true, value: get });
console.log(counts.get("a"));

class Tally extends Map {
  get(key) {
    return super.get(key) ?? 0;
  }
  add(key) {
    return this.set(key, this.get(key) + 1);
  }
}
const tally = new Tally();
for (const word of words) {
  tally.add(word);
}
console.log([...tally].join(" "), tally.get("none"));
Tally.prototype.get = () => 41;
console.log(tally.add("new").get("new"), get.call(tally, "new"));
Object.setPrototypeOf(tally, Map.prototype);
console.log(tally.get("new"), typeof tally.add);

delete Map.prototype.has;
console.log(typeof counts.has);
try {
  counts.has("a");
} catch (error) {
  console.log(error instanceof TypeError);
}
try {
  Set.prototype.add.call(counts, 1);
} catch (error) {
  console.log(error instanceof TypeError);
}
// Calls with many arguments, spread ones, and a receiver that is no table.
const record = { sum(...all) { return this.base + all.reduce((a, b) => a + b, 0); }, base: 10 };
console.log(record.sum(1, (() => 2)(), 3, 4, 5, 6, 7), record.sum(...[1, 2], 3), record.sum());
