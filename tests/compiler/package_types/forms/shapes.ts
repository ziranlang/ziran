// Tuples, classes, enums, namespaces, overloads and types of the language.
export const constTuple = ["a", 1, { b: true }] as const;
export const constObject = { kind: "x", list: [1, 2], nested: { on: true } } as const;
export const readonlyList: readonly string[] = [];
export type ReadonlyGeneric = ReadonlyArray<number>;
export type Greeting = `hello ${string}`;
export function greet(value: Greeting): Greeting {
  return value;
}
export interface Shape {
  id: number;
  name?: string;
}
export type Keys = keyof Shape;
export type NameOf = Shape["name"];
export const shape: Shape = { id: 1 };
export type TypeOfShape = typeof shape;
export type TypeOfFunction = typeof greet;
export type Part = Partial<Shape>;
export type Full = Required<Shape>;
export type Frozen = Readonly<Shape>;
export type Picked = Pick<Shape, "id">;
export type Omitted = Omit<Shape, "id">;
export type Mapped<T> = { [K in keyof T]: T[K] | null };
export type MappedShape = Mapped<Shape>;
export type ItemOf<T> = T extends (infer U)[] ? U : never;
export type ElementOf = ItemOf<string[]>;
export type Returned = ReturnType<typeof greet>;
export const plainSymbol: symbol = Symbol("s");
export abstract class Animal {
  abstract speak(loud?: boolean): string;
  protected age = 1;
  private secret = "s";
  static count = 0;
  static make(): number {
    return 1;
  }
  readonly legs: number = 4;
  get size(): number {
    return this.age;
  }
  set size(value: number) {
    this.age = value;
  }
  get half(): number {
    return this.age / 2;
  }
  chain(): this {
    return this;
  }
}
export class Dog extends Animal {
  speak(loud?: boolean): string {
    return loud ? "WOOF" : "woof";
  }
}
export class Hidden {
  #x = 1;
  read(): number {
    return this.#x;
  }
}
export function over(value: string): string;
export function over(value: number, base?: number): number;
export function over(value: string | number): string | number {
  return value;
}
export function isDog(value: unknown): value is Dog {
  return value instanceof Dog;
}
export enum Color {
  Red,
  Green = 5,
  Blue
}
export enum Word {
  A = "a",
  B = "b"
}
export const enum Fixed {
  One = 1,
  Two = 2
}
export function color(value: Color): Word {
  return value === Color.Red ? Word.A : Word.B;
}
export namespace Space {
  export interface Inner {
    a: number;
  }
  export const value: Inner = { a: 1 };
  export function run(): Inner {
    return value;
  }
}
export interface List<T> {
  value: T;
  next: List<T> | null;
}
export function list(value: number): List<number> {
  return { value, next: null };
}
export type Json = string | number | boolean | null | Json[] | { [key: string]: Json };
export function json(value: Json): Json {
  return value;
}
export function bounded<T extends Shape, K extends keyof T>(value: T, key: K): T[K] {
  return value[key];
}
export function rest(first: string, ...more: number[]): void {}
export function spread(...items: [string, number?]): void {}
export type Fn<A extends unknown[] = [], R = void> = (...items: A) => R;
export interface Callable {
  (value: string): number;
  label: string;
}
export interface Newable {
  new (value: string): Shape;
}
export function bag(value: { a: number } & { b?: string }): void {}
export type Discriminated = { kind: "a"; x: number } | { kind: "b"; y: string };
export const regexp: RegExp = /a/;
export const errors: Error[] = [];
export const weak: WeakMap<object, string> = new WeakMap();
export function* gen(): Generator<number, void, unknown> {
  yield 1;
}
export const big = 5n;
export const obj: object = {};
export const anything: any = 1;
export const top: unknown = 1;
export const buffer: ArrayBuffer = new ArrayBuffer(1);
export const view: DataView = new DataView(buffer);
export function thisArg(this: Shape, x: number): number {
  return this.id + x;
}
export default function main(value?: string): number {
  return value ? 1 : 0;
}
