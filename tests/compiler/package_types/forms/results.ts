// `undefined`, `null` and `void` in every place a type can have them.
export interface Row<T> {
  optional?: T;
  both?: T | undefined;
  must: T | undefined;
  nullable: T | null;
  either?: T | null | undefined;
  readonly run: () => void;
  method(value?: T): void;
  maybe(value: T | undefined): T | undefined;
  on?: (value: T) => void;
  later: () => Promise<void>;
  laterMaybe: () => Promise<T | undefined>;
}
export type Pair = [string, (number | undefined)?];
export type Triple = readonly [string | undefined, void | string, null];
export type Names = Record<string, number | undefined>;
export type Callback = (
  error: Error | undefined,
  done?: () => void
) => void | Promise<void>;
export type Choice = "a" | undefined;
export type Nothing = undefined;
export type Ignore = void;
export interface Bag {
  [name: string]: string | undefined;
}
export class Box<T> {
  value: T | undefined;
  note?: string;
  constructor(value?: T) {
    this.value = value;
  }
  take(): T | undefined {
    return this.value;
  }
  clear(): void {
    this.value = undefined;
  }
}
export function find(row: string): string | undefined {
  return row || undefined;
}
export function ignore(row: string): void {}
export function either(row: string): void | string {
  return row;
}
export function inferred(row: string) {
  return row ? row : undefined;
}
export function inferredVoid(row: string) {
  row.length;
}
export function inferredOnly() {
  return undefined;
}
export function nested(
  rows: (string | undefined)[],
  map: Map<string, number | undefined>
): Set<string | undefined> {
  return new Set(rows);
}
export async function later(): Promise<void> {}
export async function laterMaybe(row: string): Promise<string | undefined> {
  return row || undefined;
}
export async function inferredLater(row: string) {
  return row ? 1 : undefined;
}
export function each(
  callback: (row: string | undefined, index?: number) => void
): void {
  callback(undefined);
}
export function defaults(count = 1, name: string | undefined = undefined): number {
  return count;
}
export function identity<T = undefined>(value: T): T | undefined {
  return value;
}
export function guard(value: string | undefined): value is undefined {
  return value === undefined;
}
export const absent: undefined = undefined;
export let current: string | undefined;
export const pair: Pair = ["a"];
export const names: Names = {};
export const maybeFunction: (() => void) | undefined = undefined;
export const chained = find("a")?.length;
export const objects = { a: undefined, b: find("b"), c: ignore, d: null };
