import { createContext } from "ziran/react";

export interface Links {
  kind: "links";
  urls: string[];
}

export interface Fixed {
  readonly id: number;
  readonly list: readonly string[];
}

export const bytes: Uint8Array = new Uint8Array(2);

export function floats(): Float32Array {
  return new Float32Array(2);
}

export const day: Date = new Date(0);
export const counts: Map<string, number> = new Map([["a", 1]]);

export function year(value: Date, names: ReadonlySet<string>): number {
  return value.getUTCFullYear() + names.size;
}

export const fixed: Fixed = { id: 1, list: ["a"] };
export const point = [1, 2] as const;

export function isLinks(value: unknown): value is Links {
  return typeof value === "object";
}

export function mustBe(value: unknown, note?: string): asserts value {
  if (!value) {
    throw new Error(note ?? "missing");
  }
}

export function mustBeLinks(value: unknown): asserts value is Links {
  if (!isLinks(value)) {
    throw new Error("not links");
  }
}

export function fail(text: string): never {
  throw new Error(text);
}

export function anyObject(value: object): bigint {
  return 5n;
}

/* Uses another package without passing on its types. */
export function theme(): string {
  return typeof createContext;
}

/* A missing result and one to ignore are two different types. */
export interface Lookup {
  get: (key: string) => string | undefined;
  clear: () => void;
}

export function lookup(first?: string): Lookup | undefined {
  return first === undefined ? undefined : { get: (key) => key, clear() {} };
}
