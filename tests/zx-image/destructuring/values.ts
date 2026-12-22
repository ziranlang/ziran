let closed = 0;
class Own {
  constructor(public n: number) {}
  [Symbol.iterator](): Iterator<number> {
    let i = 0;
    const n = this.n;
    return {
      next: () =>
        i < n ? { value: ++i, done: false } : { value: undefined as any, done: true },
      return: () => {
        closed++;
        return { value: undefined as any, done: true };
      }
    };
  }
}
function* gen(): Generator<number> {
  try {
    yield 1;
    yield 2;
    yield 3;
  } finally {
    closed += 10;
  }
}
function* free() {
  yield 1;
  yield 2;
  yield 3;
}
const say = (...x: unknown[]) => {
  console.log(
    x.map((v) => (Array.isArray(v) ? "[" + v.join() + "]" : String(v))).join(" "),
    closed
  );
  closed = 0;
};
function set() {
  const [a, , c = 9, d = 8] = new Set([1, 2, 3]);
  say("set", a, c, d);
  const [h, ...r] = new Set([1, 2, 3]);
  say("setrest", h, r);
}
function map() {
  const [[k, v], z] = new Map([["k", 1]]);
  say("map", k, v, z);
  const [...all] = new Map([
    ["k", 1],
    ["m", 2]
  ]);
  say("maprest", all.length, all[1]);
}
function gens() {
  const [a, b] = gen();
  say("gen", a, b);
  const [...r] = gen();
  say("genrest", r);
  const [x, , , y] = gen();
  say("genall", x, y);
  const [p, q] = free();
  say("free", p, q);
  const [] = gen();
  say("empty");
}
function text() {
  const [a, b, c = "z"] = "é😀";
  say("text", a, b, c);
  const [f, ...r] = "a😀b";
  say("textrest", f, r.length, r);
}
function own() {
  const [a] = new Own(3);
  say("own", a);
  const [x, y, z = 7] = new Own(2);
  say("ownall", x, y, z);
  const [...r] = new Own(3);
  say("ownrest", r);
}
function assign() {
  let a = 0,
    b = 0,
    r: number[] = [];
  [a, b] = new Set([4, 5]);
  say("assign", a, b);
  [a, ...r] = gen();
  say("assignrest", a, r);
  const o = { x: 0, y: [0] };
  [o.x, o.y[0]] = new Own(3);
  say("members", o.x, o.y[0]);
  const s = new Set([1, 2]);
  const back = ([a] = s);
  say("value", back === s, a);
  [a, b] = [b, a];
  say("swap", a, b);
}
function param([a, b = 5]: Iterable<number>, { c: [d] }: { c: Set<string> }) {
  say("param", a, b, d);
}
const arrow = ([a, ...r]: Iterable<number>) => a + r.length;
function heads() {
  for (const [a, b] of [new Set([1, 2]), new Set([3])]) say("head", a, b);
  for (const [k, v] of new Map([["x", 1]])) say("mapof", k, v);
  for (const [a] of [gen(), gen()]) say("genof", a);
  let q = 0;
  for ([q] of [new Own(2)]) say("assignof", q);
}
function spread() {
  say(
    "spread",
    [...new Set([1, 2])],
    [...gen()],
    [..."a😀"],
    [...new Own(2)],
    [...new Map([["a", 1]])].length
  );
  say(
    "call",
    Math.max(...new Set([1, 7])),
    Math.max(...gen()),
    Math.max(...new Own(4))
  );
  const f = (...x: unknown[]) => x.length;
  say("callmany", f(0, ...new Set([1, 2]), ...gen(), ..."ab"));
}
function dyn(v: any) {
  const [a, b] = v;
  say("any", a, b);
  const [x, ...r] = v;
  say("anyrest", x, r);
  let p;
  [p] = v;
  say("anyassign", p);
  say("anyspread", [...v].length, Math.max(...v));
}
function un(v: number[] | Set<number>) {
  const [a, ...r] = v;
  say("union", a, r);
}
function gg<T extends Iterable<number>>(v: T) {
  const [a] = v;
  say("generic", a);
}
function fail() {
  for (const f of [
    () => {
      const [a] = 5 as any;
      return a;
    },
    () => {
      const [a] = {} as any;
      return a;
    },
    () => {
      const [a] = null as any;
      return a;
    },
    () => {
      const [
        a = (() => {
          throw new Error("default");
        })()
      ] = new Own(1).constructor === Own ? (new Set([undefined]) as any) : [];
      return a;
    },
    () => {
      const t: any = {
        set x(_: number) {
          throw new Error("set");
        }
      };
      [t.x] = new Own(3);
    }
  ]) {
    try {
      say("ok", f());
    } catch (e) {
      say(
        (e as Error).constructor.name,
        (e as Error).message === "set" || (e as Error).message === "default"
      );
    }
  }
}
function arr() {
  const [a, , c, d = 4] = [1, 2, 3];
  const [f, ...r] = [1, 2, 3];
  const t: [number, string] = [1, "x"];
  const [n, s] = t;
  const b = new Uint8Array([7, 8]);
  const [u, ...w] = b;
  say("array", a, c, d, f, r, n, s, u, Array.isArray(w), w.length);
}
set();
map();
gens();
text();
own();
assign();
param(new Set([1]), { c: new Set(["s"]) });
say("arrow", arrow(gen()));
heads();
spread();
dyn(new Set([1, 2, 3]));
dyn([1, 2]);
dyn(gen2());
un([1, 2]);
un(new Set([3, 4]));
gg(new Set([5]));
gg([6]);
fail();
arr();
function gen2() {
  let n = 0;
  return {
    [Symbol.iterator]() {
      let i = 0;
      return {
        next: () => ({ value: ++i, done: i > 2 }),
        return: () => {
          closed++;
          return {};
        }
      };
    }
  };
}
