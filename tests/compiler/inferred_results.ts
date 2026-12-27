// What a function returns follows from the flow of its body, wherever it is first used.
interface Photo { id: string; albums: string[]; note?: string }
const items: Photo[] = [{ id: "1", albums: ["a"] }];
const early: Photo = pick(0);
function pick(at: number) {
  const p: Photo | undefined = items[at];
  if (!p) throw new Error("none");
  return { ...p, albums: p.albums };
}
function plain(p: Photo | undefined) { if (!p) throw 1; return p; }
function orNull(p: Photo | undefined) { if (!p) { return null; } return p; }
function text(v: string | number) { return typeof v === "string" ? v : v.toFixed(1); }
function later(p?: Photo) { if (p === undefined) return "none"; return inner(p); }
function inner(p: Photo) { const n = p.note; if (n) return n; return p.id; }
function even(n: number): boolean { return n ? odd(n - 1) : true; }
function odd(n: number) { return n ? even(n - 1) : false; }
async function wait(p: Photo | undefined) { if (!p) throw 1; await null; return p; }
const a: Photo = plain(items[0]), b: Photo | null = orNull(undefined), c: string = text(2), d: string = later(items[0]), e: boolean = odd(3);
{ const nested: string = local(items[0]); function local(p: Photo | null) { if (p === null) throw 2; return p.id; } console.log(nested); }
const w: Photo = await wait(items[0]);
console.log(early.id, a.id, b, c, d, e, w.albums.length);

const bad = () => { throw new Error("x"); };
const bad2 = function () { throw new Error("x"); };
const bad3 = (n: number) => { if (n) { throw 1; } else { throw 2; } };
function f(t: string) { if (t === "b") return bad(); if (t === "c") return bad2(); if (t === "d") return bad3(1); return 1; }
const n: number = f("a");
const falls = (n: number) => { if (n) throw 1; };
const v: void = falls(0);
type Rule = (p: Photo) => boolean;
const rules: Record<string, () => Rule> = { any: () => () => true };
function rule(name: string) { const make = rules[name]; if (!make) return bad(); return make(); }
console.log(n, v, rule("any")(items[0]));
export {};
