// Every kind of constructor, rest parameter and named type a library can export.
export class Point {
  static origin = 7;
  static make(x: number): Point {
    return new Point(x);
  }
  x: number;
  constructor(x: number) {
    this.x = x;
  }
  add(...ds: number[]): number {
    let s = this.x;
    for (const d of ds) s += d;
    return s;
  }
}
class Multi {
  v: string;
  constructor(a: number);
  constructor(a: string, b: number);
  constructor(a: number | string, b?: number) {
    this.v = String(a) + (b ?? "");
  }
}
export { Multi };
export const holder = { new: (x: number) => x * 2, old: 1 };
export type Make = { new (x: string): { s: string }; (x: number): number };
export type Many = {
  new (x: string): { s: string };
  new (): { s: string };
  (x: number): number;
  (x: string): string;
  tag: number;
};
function both(this: any, x: any): any {
  return new.target ? { s: "made " + x } : x + 1;
}
export const Both = both as unknown as Make;
export const Lots = both as unknown as Many;
export function pairs<T>(first: string, ...rest: T[]): T[] {
  return rest;
}
export function opt(a: number, b?: number, ...c: string[]): string {
  return a + ":" + (b ?? "-") + ":" + c.join("|");
}
export function cb(f: (...xs: number[]) => number): number {
  return f(1, 2, 3);
}
export class Pair<A, B> {
  a: A;
  b: B;
  constructor(a: A, b: B) {
    this.a = a;
    this.b = b;
  }
  first(): A {
    return this.a;
  }
}
export abstract class Shape {
  abstract area(): number;
  twice(): number {
    return this.area() * 2;
  }
}
export interface Named {
  (x: number): number;
  new (x: string): Named;
  k: Named | null;
}
export type Holds = { f: Named; m: Make };
export type Gen = { new <T>(x: T): { s: T }; <T>(x: T): T; tag: number };
export const Gen = both as unknown as Gen;
export const Tagged: { <T>(x: T, ...rest: T[]): T; tag: number } = Object.assign(
  function <T>(x: T, ...rest: T[]): T {
    return x;
  },
  { tag: 4 }
) as any;
export function build(C: new (x: number) => Point): number {
  return new C(9).x;
}
export type Side = "left" | "right";
export type Step = (x: number) => number;
