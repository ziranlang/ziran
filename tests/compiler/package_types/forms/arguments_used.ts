import {
  pick,
  get,
  key,
  via,
  part,
  store,
  type Store,
  type IfString
} from "./arguments";
const o = { a: 1, b: "x" };
const p: { a: number } = pick(o, "a");
const g: number = get(o, "a");
const g2: string = get(o, "b");
const k: boolean = key(o, "b");
const v: 1 | 2 = via("a");
const w: 1 = via("a");
const i: IfString<"a"> = 1;
const t = part({ a: 1, z: "z" }, { z: "y" });
const z: string = t.z;
const s = store({ n: 1, m: "q" });
const n: number = s.all.n;
s.set({ m: "r" });
s.on("m");
const l: string = s.list[0].m;
const st: Store<{ n: number; m: string }> = s;
console.log(p.a, g, g2, k, v, w, z, n, l, st.all.m);
