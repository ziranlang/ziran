// Operations of Map and Set that compiled code does in place, and what must still be seen.
const lines = [];
const say = (...parts) => lines.push(parts.join(" "));

function count(words, table) {
  for (const word of words) table.set(word, (table.get(word) ?? 0) + 1);
  return [...table].map(([key, n]) => `${key}=${n}`).join(",");
}
const words = ["a", "b", "ab", "a", "b".concat(""), "a" + "b", "a much longer word than most", "a much longer word" + " than most"];
say(count(words, new Map()));

const odd = new Map();
for (const key of [0, -0, NaN, NaN, "0", null, undefined, true, 1n, 1n, words, words]) {
  odd.set(key, (odd.get(key) ?? 0) + 1);
}
say([...odd.values()].join(), Object.is([...odd.keys()][0], 0), odd.get(), odd.has(), odd.has(undefined));

const set = new Set();
for (let i = 0; i < 40; i++) set.add(i % 7).add("t" + (i % 5));
say(set.size, set.has("t4"), set.has(7), set.delete("t4"), set.delete("t4"), set.has("t4"));
say(set.add("last") === set, [...set].join());

const visited = [];
for (const key of set) {
  visited.push(key);
  if (key === 1) set.delete(2);
  if (key === 3) set.add("late");
}
say(visited.join());

// A subclass, an own property and a changed parent are all other functions.
class Loud extends Map {
  get(key) {
    return (super.get(key) ?? 0) + 100;
  }
  set(key, value) {
    return super.set(key + "!", value);
  }
}
say(count(["x", "y", "x"], new Loud()));
const own = new Map([["k", 1]]);
const use = (table) => [table.get("k"), table.has("k"), table.set("k", 2) === table].join();
say(use(own));
own.get = () => "own";
say(use(own), use(new Map()));

function changed(table) {
  const out = [];
  for (let i = 0; i < 4; i++) {
    if (i === 2) {
      Map.prototype.get = function (key) {
        return "changed " + key + old.call(this, key);
      };
    }
    out.push(table.get("k"));
  }
  return out.join();
}
const old = Map.prototype.get;
say(changed(new Map([["k", 1]])));
Map.prototype.get = old;
say(use(new Map([["k", 3]])));

// The method is read before its arguments run.
const before = new Map();
const set0 = Map.prototype.set;
function replaceIn(table, key) {
  table.set(key, ((Map.prototype.set = () => "new"), 5));
  return table.get(key);
}
say(replaceIn(before, "p"), before.set("q", 1));
Map.prototype.set = set0;

const weak = new WeakMap();
const object = {};
for (let i = 0; i < 3; i++) weak.set(object, (weak.get(object) ?? 0) + i);
say(weak.get(object), weak.has(object), weak.has({}), weak.delete(object), weak.has(object));
for (const wrong of [() => weak.set("text", 1), () => old.call(set, 1), () => new Set().get("x")]) {
  try {
    wrong();
    say("no error");
  } catch (error) {
    say(error instanceof TypeError);
  }
}
const record = { get: (key) => "record " + key, set: (key, value) => key + value, has: () => 3 };
say([record.get("k"), record.set("k", 1), record.has("k")].join());

// Parts of texts that share units, and texts built from them.
let long = "";
for (let i = 0; i < 600; i++) long += String.fromCharCode(97 + (i % 26));
const part = long.slice(100, 400);
say(part.length, part.slice(1).length, part.slice(-3), part.slice(5, 2) === "", part === long.substring(400, 100));
say((part + "!").length, ("!" + part).slice(0, 4), (part + part).length, part.slice(10) + long.slice(0, 3) === long.slice(110, 400) + "abc");
let grown = part;
for (let i = 0; i < 300; i++) grown += i % 10;
say(grown.length, grown.slice(298, 304), long.length, part.length);
const kept = [];
for (let i = 0; i < 3000; i++) {
  let text = "";
  for (let j = 0; j < 40; j++) text += "row " + i + ";";
  kept.push(text.slice(i % 9, 200), text.slice(-1), text.slice(3, 9));
}
let wrong = 0;
for (let i = 0; i < 3000; i++) {
  const row = "row " + i + ";";
  if (kept[3 * i] !== row.repeat(40).slice(i % 9, 200)) wrong++;
  if (kept[3 * i + 1] !== ";" || kept[3 * i + 2] !== row.repeat(2).slice(3, 9)) wrong++;
}
say(wrong);
let left = long.repeat(20), steps = 0;
while (left) {
  left = left.slice(7);
  steps++;
}
say(steps);
for (const [from, to] of [[NaN, 3], [-Infinity, Infinity], [Infinity, 1], [-3, -1], [1.9, 3.9], [-0.5, 2], [2, undefined]]) {
  say(`[${"abcdef".slice(from, to)}] [${"abcdef".substring(from, to)}]`);
}
say(`${1.5}|${-0}|${1e21}|${4294967295}|${4294967296}|${-7}|${NaN}|${null}|${undefined}|${true}`);
for (const n of [0, 9, 10, 99, 100, 999999999, 1000000000, 4294967295]) say(`${n}:${n + 1}`);
say(`${long}${1}`.length, `${1}${long}${long}`.length, `${""}${""}`.length);
const concat = String.prototype.concat;
say(`${"x"}${1}`, "x".concat(1, null, { toString: () => "o" }));
console.log(lines.join("\n"));

// A class with the names of these operations beside real tables.
class Store {
  constructor() {
    this.kept = {};
  }
  get(key) {
    return this.kept[key];
  }
  set(key, value) {
    this.kept[key] = value;
    return this;
  }
}
const stores = [new Store(), new Map(), new Store()];
for (const store of stores) console.log(count(["u", "v", "u"], Object.assign(store, { [Symbol.iterator]: function* () { yield ["u", this.get("u")]; } })));
