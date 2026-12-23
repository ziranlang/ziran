// Errors, deep calls and values that live across many collections.
function endless(n: any): any {
  return endless(n + 1) + 1;
}
let caught = "";
for (let i = 0; i < 12; i++) {
  try {
    endless(0);
  } catch (error) {
    caught += String(error).length;
  }
}
console.log(caught);

function depth(n: number): number {
  return n <= 0 ? 0 : depth(n - 1) + 1;
}
console.log(depth(300));

let order = 0;
function guarded(n: number): any {
  try {
    if (n % 3 === 0) throw new Error("e" + n);
    return n;
  } catch (error) {
    order += String(error).length;
    return -1;
  } finally {
    order++;
  }
}
let sum = 0;
for (let i = 0; i < 300; i++) sum += guarded(i);
console.log(sum, order);

const kept: any[] = [];
for (let i = 0; i < 30000; i++) {
  const made: any = { i, text: "x" + i, list: [i, i + 1] };
  if (i % 1000 === 0) kept.push(made);
}
console.log(kept.length, kept[29].text, kept[29].list[1]);

let missing: any = null;
try {
  for (let i = 0; i < 100; i++) if (i === 77) missing();
} catch (error) {
  console.log(String(error));
}

class Point {
  constructor(
    public x: number,
    public y: number
  ) {}
  add(other: Point) {
    return new Point(this.x + other.x, this.y + other.y);
  }
  get size() {
    return this.x * this.y;
  }
}
let point = new Point(0, 0);
for (let i = 0; i < 200; i++) point = point.add(new Point(1, 2));
for (let i = 0; i < 200; i++) point.x += point.y;
console.log(point.x, point.y, point.size);

const adders = [1, 2, 3].map((n) => (value: number) => value + n);
let total = 0;
for (let i = 0; i < 100; i++) total = adders[i % 3](total);
console.log(total, 7 % 0, -7 % 3, 1 / 0, 0.1 + 0.2, (2 ** 31) | 0, 5 >>> 33);
