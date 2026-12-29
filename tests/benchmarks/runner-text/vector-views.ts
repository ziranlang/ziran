// Cross several vector boundaries and leave partial blocks on both ends.
const bytes = new Uint8Array(16401);
const words = new Int32Array(4099);
const dense: number[] = [];
for (let i = 0; i < bytes.length; i++) {
  bytes[i] = i % 251;
}
for (let i = 0; i < words.length; i++) {
  words[i] = -i * 17;
  dense.push(i % 991);
}
let sum = 0;
for (let turn = 0; turn < 256; turn++) {
  sum += bytes.indexOf(252, turn) + bytes.lastIndexOf(turn % 251, bytes.length - turn);
  sum += words.indexOf(-4000 * 17) + words.lastIndexOf(-17, words.length - 3);
  sum += dense.indexOf(990, turn) + dense.lastIndexOf(0, dense.length - 1 - turn);
  if (dense.includes(2000) || words.includes(1.5)) {
    throw new Error("unexpected match");
  }
  bytes.reverse();
  words.reverse();
  sum += bytes[turn] + words[turn];
}
console.log(sum);
console.log("ΩλЖπéאعД".repeat(6));
