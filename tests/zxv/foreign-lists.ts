import { numbers as pythonNumbers, record as pythonRecord, shown as pythonShown } from "./foreign-lists.py";

/** Collections made here and looped over in Lua. */
export function numbers(): number[] {
  return [30, 10, 20];
}
export function names(): string[] {
  return ["b", "ä", "c"];
}
export function record(): Record<string, number> {
  return { zebra: 1, apple: 2, "10": 3, "2": 4, mid: 5 };
}
export function calendar(): { year: number; month: number; day: number; hour: number } {
  return { year: 2001, month: 2, day: 3, hour: 12 };
}
export function map(): Map<string, number> {
  return new Map([["zebra", 1]]);
}
export function bytes(): Uint8Array {
  return new Uint8Array([9, 7, 8]);
}
export function halves(): Float64Array {
  return new Float64Array([1.5, 0.5]);
}
class Point {
  x = 1;
  y = 2;
  sum(): number {
    return this.x + this.y;
  }
}
export function point(): Point {
  return new Point();
}
export function shown(list: (number | string)[]): string {
  return list.join(",") + ":" + list.length;
}
/** The other direction: a Lua table looped over here. */
export function total(list: number[]): number {
  let sum = 0;
  for (const item of list) {
    sum += item;
  }
  return sum;
}
export const python = { numbers: pythonNumbers, record: pythonRecord, shown: pythonShown };

/** Built-in types and classes, whose functions Lua reaches as fields. */
class Shape {
  static sides = 4;
  static get label(): string {
    return "shape";
  }
  static make(): string {
    return "made";
  }
}
class Square extends Shape {}
export function type(name: string): any {
  const types: Record<string, any> = { Array, Object, Number, Proxy, Date, Square };
  return types[name];
}
