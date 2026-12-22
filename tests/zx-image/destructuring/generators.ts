let closed = 0;
function* gen(n = 3): Generator<number> {
  try {
    for (let i = 1; i <= n; i++) yield i;
  } finally {
    closed++;
  }
}
const later = <T>(x: T) => new Promise<T>((r) => setTimeout(() => r(x), 1));
function* inner(): Generator<any, any, any> {
  const [a, b = yield "ask"] = new Set([1]);
  yield a + b;
  let c: number;
  [c] = gen();
  yield c;
  for (const [k, v] of new Map([["m", 2]])) yield k + v;
  const [x, ...r] = gen();
  yield r.length + (x ?? 0);
  const {
    p,
    q: [q = 4, ...rest],
    ...o
  } = { p: 1, q: new Set<number>(), z: 2, w: 3 };
  yield [p, q, rest.length, Object.keys(o).join()].join("|");
  var [v1, , v3] = "a😀c";
  yield v1 + v3;
  let [y, z]: number[] = [5, 6];
  yield y * z;
  try {
    throw new Set(["e1", "e2"]);
  } catch ([e1, e2]: any) {
    yield e1 + e2;
  }
  try {
    throw { code: 7 };
  } catch ({ code, text = "none" }: any) {
    yield code + text;
  }
  for (const [m, n = yield "inside"] of [new Set([1]), new Set([2, 3])]) yield m + n;
  const [
    t = (() => {
      throw new Error("boom");
    })()
  ] = (function* () {
    try {
      yield undefined;
    } finally {
      closed += 10;
    }
  })() as any;
  yield t;
}
const g = inner();
const out: unknown[] = [];
let send: unknown = undefined;
try {
  for (;;) {
    const s = g.next(send) as any;
    if (s.done) break;
    out.push(s.value);
    send = 40;
  }
} catch (e) {
  out.push((e as Error).message);
}
console.log(out.join(" "), closed);
const early = (function* () {
  const [a, b = yield 1] = (function* () {
    try {
      yield 5;
      yield undefined;
      yield 6;
    } finally {
      closed += 100;
    }
  })() as any;
  yield a + b;
})();
early.next();
console.log(early.return(9 as any).value, closed);
async function* ag(): AsyncGenerator<any> {
  const [a, b = await later(3)] = new Set([1]);
  yield a + b;
  const { c, ...d } = await later({ c: 1, e: 2 });
  yield c + Object.keys(d).join();
  for (const [k] of new Map([["z", 1]])) {
    await later(0);
    yield k;
  }
}
(async () => {
  for await (const v of ag()) console.log(v, closed);
})();
