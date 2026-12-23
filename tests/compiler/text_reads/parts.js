// The parts of texts, numbers of texts, plain comparisons and table methods that
// compiled code answers without a call, and what makes it ask the ordinary way.
const places = [0, 1, 2.9, -1, -2.5, 7, -0, NaN, Infinity, -Infinity, undefined, null, "2"];
const show = (value) => (typeof value === "string" ? JSON.stringify(value) : String(value));

function parts(text) {
  let line = "";
  for (const from of places) {
    line += show(text.slice(from)) + show(text.substring(from));
    for (const to of places) {
      line += show(text.slice(from, to)) + show(text.substring(from, to));
    }
  }
  return line;
}

function numbers(values) {
  const line = [];
  for (const value of values) {
    line.push(show(Number(value)), show(String(value)));
  }
  return line.join(" ");
}

function orders(values) {
  let line = "";
  for (const a of values) {
    for (const b of values) {
      line += (a === b ? "=" : "!") + (a !== b ? "!" : "=") + (a < b ? "<" : ".") + (a >= b ? ">" : ".") + (a == b ? "~" : " ");
    }
    line += "\n";
  }
  return line;
}

function count(words, table) {
  for (const word of words) {
    table.set(word, (table.get(word) ?? 0) + 1);
  }
  return [...table].join(" ");
}

console.log(parts("abcdef"));
console.log(parts(""));
console.log(parts("\ud83d\ude00é"));
console.log(numbers(["0", "7", "007", "123456789012345", "1234567890123456", "9007199254740993", "", " 5", "5 ", "-3", "1e3", "0x1f", "1_0", "x", "٣"]));
console.log(numbers([0, -0, 7, 255, 4294967295, 4294967296, -12, 0.1, 1e21, 1e-7, NaN, Infinity, true, null, undefined]));
const one = {}, list = [1];
console.log(orders([0, -0, 1, NaN, "", "a", "ab", "b", "1", true, false, null, undefined]));
console.log([one === one, one === {}, list === list, list !== [1], one === null, null === undefined].join());

const words = "a b a the a b".split(" ");
console.log(count(words, new Map()));
class Loud extends Map {
  set(key, value) {
    return super.set(key + "!", value);
  }
}
console.log(count(words, new Loud()));
const own = new Map();
own.set = function (key, value) { return Map.prototype.set.call(this, key, value * 2); };
console.log(count(words, own));
const { get, size } = new Map([[1, 2]]);
console.log(get.call(new Map([[3, 4]]), 3), size, new Map().missing, new Map().set === Map.prototype.set);

const { slice, substring } = String.prototype, set = Map.prototype.set;
String.prototype.slice = function (from) { return "own " + from; };
String.prototype.substring = () => "ours";
Map.prototype.set = function (key, value) { return set.call(this, key, value + 10); };
console.log("abc".slice(1), "abc".substring(1), count(words, new Map()));
String.prototype.slice = slice;
String.prototype.substring = substring;
Map.prototype.set = set;
console.log("abc".slice(1), "abc".substring(1), count(words, new Map()));
