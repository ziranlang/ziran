// Searches in a text give what Node gives, also with places, other operands and after a
// method was replaced.
const lines = [];
const texts = ["", "a", "abcabc", "héllo wörld", "aaaa", "\ud83d\ude00x\ud83d", "x".repeat(200) + "yz"];
const parts = ["", "a", "abc", "c", "wör", "aa", "\ude00", "yz", "missing"];
const places = [0, 1, 3, -1, 0.9, -0.5, NaN, Infinity, -Infinity, 199, 1e20];
function all(text, part) {
  return [text.indexOf(part), text.lastIndexOf(part), text.includes(part),
          text.startsWith(part), text.endsWith(part)];
}
function from(text, part, at) {
  return [text.indexOf(part, at), text.lastIndexOf(part, at), text.includes(part, at),
          text.startsWith(part, at), text.endsWith(part, at)];
}
for (let round = 0; round < 2; round++) {
  for (const text of texts) {
    for (const part of parts) {
      lines.push(all(text, part).join());
      for (const at of places) lines.push(from(text, part, at).join());
      lines.push(from(text, part, undefined).join());
    }
  }
}
let sum = 0;
for (const line of lines) for (let i = 0; i < line.length; i++) sum = (sum * 31 + line.charCodeAt(i)) % 1000003;
console.log(lines.length, sum, lines[40], lines[300]);
// Lists have methods of the same names.
console.log(all2([1, "a", 2]).join(), "null undefined 5".indexOf(undefined), "a5".includes(5), "null".startsWith(null));
function all2(list) {
  return [list.indexOf("a"), list.lastIndexOf(2), list.includes(3)];
}
try {
  "a".includes(/a/);
} catch (error) {
  console.log(error instanceof TypeError);
}
const kept = String.prototype.indexOf;
String.prototype.indexOf = function (part) { return "mine " + part; };
console.log(all("abc", "c").join());
String.prototype.indexOf = kept;
console.log(all("abc", "c").join());
