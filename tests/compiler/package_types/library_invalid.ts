import {
  anyObject,
  bytes,
  counts,
  fixed,
  floats,
  isLinks,
  type Links,
  lookup,
  type Lookup,
  point,
  year
} from "./library";
declare const raw: unknown;
// Every statement below is wrong.
export const a: string[] = raw.urls;
anyObject(5);
export const b: number = isLinks(raw) ? raw.kind : 0;
export const c: Links = { kind: "other", urls: [] };
fixed.id = 2;
export const i: string | undefined = counts.get("a");
counts.set(1, 1);
year("2026", new Set(["a"]));
year(new Date(), new Set([1]));
export const f: string = bytes[0];
export const g: number = floats();
export const h: Float32Array = bytes;
export const d: string[] = fixed.list;
export const e: 2 = point[0];
point[0] = 1;
export const j: Lookup = lookup("a");
export const k: string = lookup("a")!.get("a");
export const l: undefined = lookup("a")!.clear();
