// Templates and appended texts of every short length, with numbers of every form.
const numbers = [0, -0, 1, 9, 10, 99, 100, 999, 1000, 9999, 10000, 99999, 100000, 999999, 1e6,
                 9999999, 1e7, 99999999, 1e8, 999999999, 1e9, 4294967295, 4294967296, -1, 0.5,
                 1.25e-7, 1e21, NaN, Infinity, -Infinity, 123456.789];
const letters = "abcdefghijklmnopqrstuvwxyzäöü€\ud83d\ude00".repeat(8);
let sum = 0;
function add(text) {
  sum = (sum * 31 + text.length) % 1000003;
  for (let i = 0; i < text.length; i++) sum = (sum * 31 + text.charCodeAt(i)) % 1000003;
}
for (let round = 0; round < 2; round++) {
  for (const a of numbers) {
    add(`${a}`);
    for (const b of numbers) add(`${a}:${b}`);
    add(`${a}${a + 0.5}${a - 0.25}`);
  }
  for (let n = 0; n <= 140; n++) {
    const part = letters.slice(1, 1 + n);
    add(part);
    add(`<${part}>`);
    add(`${n}${part}${part}${n / 4}`);
    let text = "";
    for (let i = 0; i < n; i++) text += letters[i];
    text += part;
    const other = text;
    text += "!";
    add(text);
    add(other);
  }
}
const some = letters.slice(3, 9), one = 7;
console.log(sum, `${one}/${some}/${1.5}/${2.5}/${some}`, `${numbers.slice(0, 5)}`, `${null} ${undefined} ${true}`);
