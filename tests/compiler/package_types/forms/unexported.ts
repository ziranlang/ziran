// Types that an export needs and does not export itself, and tuple positions.
import { type Base, type Plain } from "./other";
export enum Mode {
  On,
  Off
}
export type { Plain } from "./other";
interface Tree<T> {
  value: T;
  left?: Tree<T>;
  right?: Tree<T>;
}
interface Hid {
  a: number;
  self?: Hid;
}
class Priv<T> {
  items: T[] = [];
  add(x: T): this {
    this.items.push(x);
    return this;
  }
}
export function tree(v: number): Tree<number> {
  return { value: v };
}
export function treeOf<T>(v: T): Tree<T> {
  return { value: v };
}
export function hid(): Hid {
  return { a: 1 };
}
export function priv(): Priv<string> {
  return new Priv<string>();
}
export function base(v: Base<string>, m: Mode): Plain {
  return { p: v.v.length + m };
}
export function cond<T>(v: T): T extends string ? number : boolean {
  return (typeof v === "string") as any;
}
export type Labeled = [first: string, second?: number, ...others: boolean[]];
export interface Ext extends Plain {
  q: Labeled;
}
export type Deep = { [K in "a" | "b"]?: readonly [K, number?] };
export class Meth {
  over(x: string): string;
  over(x: number): number;
  over(x: any): any {
    return x;
  }
  static of<T>(x: T): T[] {
    return [x];
  }
  map<U>(f: (x: number) => U): U {
    return f(1);
  }
}
export const fnConst = async (
  x?: string,
  ...r: [number, string?][]
): Promise<void> => {};
export type Loop<T> = T | Loop<T>[];
export type Pred = (x: unknown) => x is string;
export function make<T extends { id: number } = { id: number }>(x: T): Map<string, T> {
  return new Map([["a", x]]);
}
