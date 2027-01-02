import { print } from "ziran";
import { namedPoint, point } from "./points.c";

interface Point {
  x: number;
  y: number;
  count: number;
  little: number;
  tiny: number;
  on: boolean;
  sum(): number;
  product(): number;
  move(x: number): Point;
  name(): string;
}

/* Every store keeps what the field of the class can hold. */
function stores(p: Point) {
  p.x = 0.1;
  p.y = 16777217;
  print(p.x, p.y);
  p.x += 0.2;
  p.y++;
  print(p.x, p.y);
  p.count = 2147483647;
  p.count++;
  p.little = 40000;
  p.tiny = 200;
  print(p.count, p.little, p.tiny);
  p.count = 7.9;
  p.count *= 1.5;
  p.on = true;
  print(p.count, p.on);
  const key = ["x", "tiny"];
  for (const name of key) {
    (p as any)[name] = 300.3;
  }
  print(p.x, p.tiny);
}

/* The same field in a loop, where the compiler keeps what it learned. */
function steps(p: Point, count: number) {
  p.x = 0;
  p.count = 0;
  for (let i = 0; i < count; i++) {
    p.x += 0.1;
    p.count += 100000000;
  }
  return p.x + " " + p.count;
}

function calls(list: Point[]) {
  let total = 0;
  for (let round = 0; round < 50; round++) {
    for (const p of list) {
      total += p.sum() - p.product();
    }
  }
  return total;
}

export function main() {
  const a = point(1, 2) as Point;
  const b = namedPoint(3, 4) as Point;
  print(a.sum(), a.product(), b.sum(), b.product());
  print(a.move(2) === a, a.x, b.move(1).x, b.y);
  print(a.name(), b.name());
  const sum = a.sum;
  a.x = 10;
  print(sum(), Object.keys(a).join(","), "sum" in a, Object.hasOwn(a, "sum"));
  print(calls([a, b, a]));
  stores(a);
  print(steps(a, 30), steps(b, 1000));
  /* A method of the object itself goes before the shared one. */
  (a as any).name = () => "own";
  print(a.name(), b.name());
  const plain: any = { x: 0.1, count: 1.5 };
  const list = [a, plain, b];
  for (const item of list) {
    item.x = 0.1;
    item.count = 2.5;
  }
  print(list.map((item) => item.x + " " + item.count).join(", "));
}
