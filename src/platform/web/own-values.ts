// A value of each kind that a browser makes itself, by the numbers of ZX01's parents.
// The parent of the value is the parent of the kind, so no parent needs a name here.
import { DataView, numericViews } from "./views.ts";

const parentOf = Object.getPrototypeOf;
const iterate = (value: Iterable<unknown>) => value[Symbol.iterator]();
function* generator() {}
async function* asyncGenerator() {}

const values: Record<number, () => unknown> = {
  1: () => ({}),
  2: () => [],
  3: () => () => undefined,
  4: () => async () => undefined,
  5: () => generator,
  6: () => asyncGenerator,
  7: () => true,
  8: () => 0,
  9: () => "",
  10: () => 0n,
  11: () => Symbol(),
  12: () => Promise.resolve(),
  // Parents that several kinds share, seen from one of these.
  13: () => parentOf(iterate([])),
  14: () => parentOf(parentOf(asyncGenerator())),
  15: () => parentOf(generator()),
  16: () => parentOf(asyncGenerator()),
  17: () => parentOf(new Uint8Array()),
  20: () => iterate([]),
  21: () => iterate(""),
  22: () => iterate(new Map()),
  23: () => iterate(new Set())
};

// Tables and errors follow the numbers of the builtins that make them, and buffers
// their kinds in NUMERIC_ARRAY. MAKER gives the builtin with a number.
const TABLES = 32;
const BUFFERS = 48;
const ERRORS = 64;

export function ownParent(
  kind: number,
  maker: (id: number) => { prototype: object }
): object | undefined {
  if (kind >= TABLES && kind < TABLES + 6) {
    return maker(kind + 73).prototype;
  }
  if (kind >= ERRORS && kind < ERRORS + 9) {
    return maker(kind + 54).prototype;
  }
  if (kind > BUFFERS && kind < ERRORS) {
    const others = { 1: ArrayBuffer, 12: DataView, 15: globalThis.SharedArrayBuffer };
    return (others[kind - BUFFERS] ?? numericViews[kind - BUFFERS - 2])?.prototype;
  }
  const value = values[kind]?.();
  return value === undefined ? undefined : parentOf(value);
}
