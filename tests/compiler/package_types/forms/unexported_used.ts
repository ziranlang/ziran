import {
  type Plain,
  Mode,
  tree,
  treeOf,
  hid,
  priv,
  base,
  cond,
  type Labeled,
  type Ext,
  type Deep,
  Meth,
  fnConst,
  type Loop,
  type Pred,
  make
} from "./unexported";
const t = tree(1);
const l: number | undefined = t.left?.right?.value;
const t2 = treeOf("a");
const s: string = t2.value;
const s2: string | undefined = t2.left?.value;
const h = hid();
const ha: number | undefined = h.self?.a;
const p = priv();
p.add("x").add("y");
const pl: string[] = p.items;
const b: Plain = base({ v: "abc" }, Mode.Off);
const c: number = cond("a");
const lb: Labeled = ["a"];
const lb2: Labeled = ["a", 1, true, false];
const lb3: boolean = lb2[3] as boolean;
const x: Ext = { p: 1, q: lb };
const d: Deep = { a: ["a"], b: ["b", 2] };
const m = new Meth();
const m1: string = m.over("a");
const m2: number = m.over(1);
const m3: string[] = Meth.of("a");
const m4: string = m.map((n) => "x" + n);
fnConst();
fnConst("a", [1], [2, "b"]);
const lo: Loop<number> = [1, [2, [3]]];
const pr: Pred = (v): v is string => typeof v === "string";
const mk = make({ id: 1, name: "n" });
const nm: string | undefined = mk.get("a")?.name;
console.log(l, s, s2, ha, pl.length, b.p, m1, m2, m3.length, m4, nm);
