let closed = 0;
function* gen(n = 3): Generator<number> {
  try {
    for (let i = 1; i <= n; i++) yield i;
  } finally {
    closed++;
  }
}
const say = (...x: unknown[]) => {
  console.log(
    x.map((v) => (Array.isArray(v) ? "[" + v.join() + "]" : String(v))).join(" "),
    closed
  );
  closed = 0;
};
export const [topA, topB = 5, ...topR] = new Set([1]);
export let [mutable] = gen();
mutable += 10;
var [v1, v2] = new Set(["p", "q"]);
var [v1] = new Set(["again"]);
const later = <T>(x: T) => new Promise<T>((r) => setTimeout(() => r(x), 1));
class Box {
  items: Set<number> = new Set([1, 2]);
  base = 100;
  first() {
    const [a = this.base, , c = this.base] = this.items;
    return a + c;
  }
  static [Symbol.iterator] = function* () {
    yield "static";
  };
  set() {
    [this.base] = gen();
    return this.base;
  }
}
class Sub extends Box {
  get() {
    const [a = super.first()] = new Set<number>();
    return a;
  }
}
async function waits() {
  const [a, b = await later(7)] = new Set([1]);
  say("await default", a, b);
  let c = 0,
    d = 0;
  [c, d = await later(8)] = gen(1);
  say("await assign", c, d);
  const [e] = await later(new Set([9]));
  say("await source", e);
  async function* ag() {
    yield new Set([1, 2]);
    yield new Set([3, 4]);
  }
  for await (const [x, y] of ag()) say("for await", x, y);
  for (const [x, y = await later(x)] of [new Set([1]), new Set([2, 3])])
    say("await head", x, y);
  try {
    const [z = await Promise.reject(new Error("no"))] = new Set<number>();
    say(z);
  } catch (err) {
    say("rejected", (err as Error).message);
  }
  try {
    let q;
    [q = await Promise.reject(new Error("no2"))] = (function* () {
      try {
        yield undefined;
      } finally {
        closed += 5;
      }
    })() as any;
    say(q);
  } catch (err) {
    say("rejected closes", (err as Error).message);
  }
}
function closures() {
  const fs: (() => number)[] = [];
  for (const [a, b = a * 2] of [new Set([1]), new Set([2]), new Set([3, 9])])
    fs.push(() => a + b);
  say(
    "closures",
    fs.map((f) => f())
  );
}
function caught() {
  try {
    throw new Set(["e1", "e2"]);
  } catch ([a, b]: any) {
    say("catch", a, b);
  }
}
function nested() {
  const {
    a: [x, [y, ...z]],
    ...o
  } = { a: new Set<any>([1, new Set([2, 3, 4])]), b: 1 };
  say("nested", x, y, z, Object.keys(o));
  const [
    {
      p,
      q: [r]
    }
  ] = new Set([{ p: 1, q: "str" }]);
  say("mix", p, r);
  const [[a], [b]] = [new Set([1]), [2]] as const;
  say("inarray", a, b);
}
function early(): string {
  for (const [a] of [gen(), gen()]) {
    if (a === 1) return "early" + a;
  }
  return "no";
}
function order() {
  const log: string[] = [];
  const it = {
    [Symbol.iterator]() {
      log.push("open");
      let i = 0;
      return {
        get next() {
          log.push("get next");
          return () => {
            log.push("next");
            return {
              get done() {
                log.push("done");
                return i++ > 1;
              },
              get value() {
                log.push("value");
                return undefined;
              }
            };
          };
        },
        get return() {
          log.push("get return");
          return () => {
            log.push("return");
            return {};
          };
        }
      };
    }
  };
  const d = (n: string) => (log.push("default " + n), n);
  const [a = d("a"), , b = d("b"), c = d("c")] = it as any;
  say(a, b, c, log.join());
}
function typed() {
  let n: number, m: number;
  [n, m] = new Set([1.5, 2.5]);
  let s = 0;
  for (let i = 0; i < 3; i++) {
    const [p, q] = new Set([i, i + 1]);
    s += p * q;
  }
  say("typed", n + m, s);
  const [u, v] = new Uint8Array([200, 100]);
  say("bytes", u + v);
}
function args(...[a, b]: number[]) {
  say("rest param", a, b);
}
function a2(this: unknown, [x]: string) {
  say("str param", x);
}
function reads(v: { list?: Iterable<number> }) {
  const { list: [a, b] = new Set([7, 8]) } = v;
  say("obj default", a, b);
}
async function main() {
  say("top", topA, topB, topR, mutable, v1, v2);
  say("box", new Box().first(), new Box().set(), new Sub().get());
  const [st] = Box as any;
  say("static", st);
  await waits();
  closures();
  caught();
  nested();
  say(early());
  order();
  typed();
  args(1, 2);
  a2("xy");
  reads({});
  reads({ list: new Set([1]) });
}
main();
