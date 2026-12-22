import {
  anyObject,
  bytes,
  counts,
  day,
  fail,
  fixed,
  floats,
  isLinks,
  mustBe,
  mustBeLinks,
  lookup,
  type Lookup,
  point,
  year
} from "./library";

declare const raw: unknown;
export const urls: string[] = isLinks(raw) ? raw.urls : [];
export function asserted(value: unknown): string {
  mustBeLinks(value);
  return value.urls[0];
}
export function present(value: string | null): string {
  mustBe(value);
  return value;
}
export function orFail(value: string | null): string {
  if (value === null) fail("no");
  return value;
}
export const big: bigint = anyObject({});
export const list: readonly string[] = fixed.list;
export const size: number = bytes.length + bytes[0] + floats().length + floats()[1];
export const same: Uint8Array = bytes.subarray(1);
export const when: number = year(new Date(), new Set(["a"])) + day.getTime();
export const count: number | undefined = counts.get("a");
export const packed: Float32Array = floats();
export const x: 1 = point[0];
export function looked(): string {
  let found: Lookup | undefined;
  found = lookup("a");
  const clear: () => void = found!.clear;
  clear();
  return found!.get("a") ?? (lookup(undefined) === undefined ? "none" : "one");
}
