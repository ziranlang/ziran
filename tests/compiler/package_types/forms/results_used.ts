import {
  find,
  type Row,
  type Pair,
  type Triple,
  type Names,
  type Callback,
  type Choice,
  type Nothing,
  type Bag,
  Box,
  either,
  inferred,
  inferredOnly,
  nested,
  later,
  laterMaybe,
  each,
  defaults,
  identity,
  guard,
  absent,
  current,
  pair,
  names,
  maybeFunction,
  chained,
  objects
} from "./results";
let a: string | undefined;
a = find("x");
const l: number = a!.length;
const row: Row<number> = {
  must: undefined,
  nullable: null,
  run() {},
  method() {},
  maybe: (v) => v,
  later: async () => {},
  laterMaybe: async () => 1
};
row.must = 2;
row.optional = 3;
const rn: number | undefined = row.maybe(1);
row.on?.(2);
row.method(1);
const p1: Pair = ["a"];
const p2: Pair = ["a", 2];
const p3: Pair = ["a", undefined];
const p4: number | undefined = pair[1];
const [q, w] = pair;
const ww: number | undefined = w;
const qq: string = q;
const t: Triple = [undefined, "x", null];
const nn: Names = { a: 1, b: undefined };
const n1: number | undefined = names["z"];
const cb: Callback = (error, done) => {
  if (error) throw error;
  done?.();
};
const cb2: Callback = async () => {};
const ch: Choice = undefined;
const no: Nothing = undefined;
const bg: Bag = { a: "x", b: undefined };
const box = new Box<string>("a");
const bt: string | undefined = box.take();
box.clear();
box.value = undefined;
box.note = "x";
const bx: Box<string> = box;
const e1: void | string = either("a");
const i1: string | undefined = inferred("a");
const i2: undefined = inferredOnly();
const ns: Set<string | undefined> = nested(["a", undefined], new Map([["a", 1]]));
export async function go(): Promise<number> {
  await later();
  const x: string | undefined = await laterMaybe("a");
  return x ? x.length : 0;
}
each((r, i) => {
  const z: string | undefined = r;
});
each(() => 1);
const df: number = defaults() + defaults(1, undefined);
const id: number | undefined = identity(1);
const id2: string | undefined = identity<string>("a");
export function gd(v: string | undefined): number {
  return guard(v) ? 0 : v.length;
}
const ab: undefined = absent;
const cu: string | undefined = current;
if (maybeFunction) maybeFunction();
const ci: number | undefined = chained;
const oo: string | undefined = objects.b;
const od: null = objects.d;
const oa: undefined = objects.a;
console.log(l, rn, p4, qq, n1, bt, df, id, oo);
