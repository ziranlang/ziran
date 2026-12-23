// Conversions between Numbers and words, and typed arrays of every kind.
function bits(n: number): number {
  let value = 1;
  for (let i = 0; i < n; i++) {
    value = Math.imul(value, 31) + i;
    value = (value << 7) | (value >>> 25);
    value ^= value >> 3;
  }
  return value;
}
console.log(bits(100), bits(101) >>> 0);

function edges(value: number): string {
  let text = "";
  for (let i = 0; i < 6; i++) {
    text +=
      [value | 0, value >>> 0, ~~value, value % 7, -value, value / 0].join() + ";";
    value = value * 1024.5 - i;
  }
  return text;
}
for (const value of [
  0,
  -0,
  1.9,
  -1.9,
  2147483647,
  -2147483649,
  4294967296,
  1e300,
  NaN,
  Infinity
])
  console.log(edges(value));

const kinds: any[] = [
  Int8Array,
  Uint8Array,
  Uint8ClampedArray,
  Int16Array,
  Uint16Array,
  Int32Array,
  Uint32Array,
  Float32Array,
  Float64Array
];
for (const Kind of kinds) {
  const list: any = new Kind(16);
  for (let round = 0; round < 4; round++)
    for (let i = 0; i < 18; i++) list[i] = (i - 5) * 70000.5 + round;
  let sum = 0;
  for (let i = 0; i < list.length; i++) sum += list[i];
  console.log(Kind.name, list[3], list[7], sum, list[16], list[-1], list[1.5]);
}

const long: any = [];
for (let i = 0; i < 100; i++) long[i] = i * 1.5;
long[150] = 7;
let holes = 0;
for (let i = 0; i < long.length; i++) if (long[i] === undefined) holes++;
console.log(long.length, holes, long[99]);
