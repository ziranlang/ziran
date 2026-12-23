// Reading and writing numbers, and searching, each with a short way and a general one.
let seed = 12345;
function next(limit: number): number {
  seed = (seed * 1103515245 + 12345) % 2147483648;
  return seed % limit;
}

const written = ["0", "-0", "7", ".5", "5.", "-.25", ".", "-", "", " 12 ", "+3", "1e3",
  "1.2.3", "--1", "1-", "0x1f", "0b101", "Infinity", "-Infinity", "1_000", "00012",
  "123456789012345", "1234567890123456", "12345678901234567890", "0.1", "0.30000000000000004",
  "9007199254740993", "3.141592653589793", "99999999999999.9", "0.000001", "0.0000001", "٣"];
console.log(written.map((text) => {
  const value = Number(text);
  return Object.is(value, -0) ? "-0" : String(value);
}).join(" "));

const values = [0.1 + 0.2, 1 / 3, 100, 1e15, 1e21, 1.5e300, 123456.789, 0.000001, 1e-7, 5e-324,
  1.7976931348623157e308, 999999999999999, 99999999.9999999, 4503599627370497.5, 0.1, 1.005,
  8.41, 2.675, 1e14 + 0.5, 72057594037927940];
console.log(values.map(String).join(" "));

let sum = 0;
let wrong = 0;
for (let i = 0; i < 20000; i++) {
  const whole = next(1000000);
  const value = (whole + next(1000) / 1000) / 10 ** next(5);
  const text = String(value);
  if (Number(text) !== value) {
    wrong++;
  }
  for (let k = 0; k < text.length; k++) {
    sum = (sum * 31 + text.charCodeAt(k)) % 1000000007;
  }
}
console.log(wrong, sum);

const letters = String.fromCharCode(97, 98, 99, 0x20ac, 0x4100, 0x0061, 0);
let found = 0;
for (let i = 0; i < 3000; i++) {
  let text = "";
  const length = next(14);
  for (let k = 0; k < length; k++) {
    text += letters.charAt(next(7));
  }
  let part = letters.charAt(next(7));
  if (next(2)) {
    part += letters.charAt(next(7));
  }
  const start = next(16);
  found = (found * 31 + text.indexOf(part, start) + 2) % 1000000007;
  found = (found * 31 + text.replaceAll(part, "<$&>").length) % 1000000007;
  found = (found * 31 + text.replace(part, "").length) % 1000000007;
  found = (found * 31 + text.split(part).length) % 1000000007;
}
console.log(found);
console.log("abc".replaceAll("", "-"), "abc".replace("", "-"), "".replaceAll("", "x"),
  "abc".indexOf("", 9), "aaaa".replaceAll("aa", "b"), "abcabcabc".indexOf("abc", 1));
console.log([65, 0, 0x20ac, 65536 + 66, -1, 66.9, NaN].map((unit) =>
  String.fromCharCode(unit).charCodeAt(0)).join(" "));
