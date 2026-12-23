// Blocks of a generator reuse names, and every turn of a waiting loop has its own variables.
const all = (list) => list.map((f) => f()).join();
const fs = [];
function* loops() {
  for (const x of [1, 2, 3]) { fs.push(() => x); yield x; }
  for (let i = 0; i < 3; i++) { let k = i * 2; fs.push(() => i, () => k++, () => k); yield i; i += 0; }
  for (const key in { a: 1, b: 2 }) { fs.push(() => key); yield key; }
  let n = 0;
  while (n < 2) { const at = n++; let late; fs.push(() => at, () => late); yield at; late = at + 10; }
  do { const at = n--; fs.push(() => -at); yield at; } while (n);
}
console.log([...loops()].join(), all(fs));
const s = "outer";
function* shadow(a) {
  yield s; { let s = "inner"; yield s; { const s = [a]; yield s[0]; } yield s; } yield s;
  if (a) { let q = 1; yield q; } if (a) { let q = 2; yield q; }
  switch (a) { case 7: { let q = 3; yield q; break; } default: let q = 4; yield q; }
}
console.log([...shadow(7)].join(), [...shadow(1)].join());
function* patterns(n) {
  const made = [];
  for (const { a, b = 2, ...c } of [{ a: 1, d: 5 }, { a: 3, b: 4 }]) { let n = a + b; made.push(() => [n, a, c.d]); yield n; }
  for (let [i, j] = [0, 9]; i < j; i += 4, j--) { made.push(() => i + ":" + j); yield i; }
  yield n; yield made.map((f) => f()).join("|");
}
console.log([...patterns(7)].join());
function* functions() {
  const kept = [];
  for (const x of ["p", "q"]) {
    kept.push(even, () => named.name + named(1)); const named = (d) => d ? named(0) : x;
    function even(k = 2) { return k ? odd(k - 1) : "even" + x; }
    function odd(k) { return k ? even(k - 1) : "odd" + x; }
    class Thing { static label = x; get() { return x + Thing.name; } }
    kept.push(() => new Thing().get() + Thing.label);
    const o = { m() { return this.v + x; }, v: "v", get g() { return x; }, f: () => x };
    kept.push(() => o.m() + o.g + o.f() + o.f.name + o.m.name);
    const anonymous = function () { return anonymous.name; }; kept.push(anonymous);
    yield even.name + named.name + Thing.name;
  }
  yield all(kept);
}
console.log([...functions()].join());
function* caught(e) {
  const kept = [];
  for (const t of [1, 2]) { try { yield t; throw { t, deep: [t * 5] }; } catch ({ t, deep: [d] }) { kept.push(() => t + d); yield d; } finally { let t = "f"; yield t; } }
  try { throw 5; } catch (e) { yield e; kept.push(() => e); }
  yield e; yield all(kept);
}
console.log([...caught(9)].join());
function* switches() {
  const kept = [];
  outer: for (const x of [1, 2, 3]) {
    switch (x) { case 1: let y = x * 3; kept.push(() => y); yield y; continue outer; case 2: let w = 8; kept.push(() => w); yield w; break; default: break outer; }
    yield "after" + x;
  }
  yield all(kept);
}
console.log([...switches()].join());
function* whole(list) {
  let sum = 0; const kept = [];
  for (const v of list) { if (v === 2) continue; if (v > 3) break; let twice = v * 2; sum += twice; kept.push(() => twice); }
  var seen; for (const v of list) { var seen = v; } yield seen;
  for (const v of list) { if (v === 3) return yield sum + all(kept); }
}
console.log([...whole([1, 2, 3, 4])].join());
async function* later() { for (const x of [1, 2]) { let y = await x; fs.push(() => x + y); yield y; } for await (const z of [3, 4]) { fs.push(() => z); yield z; } }
fs.length = 0; const got = []; for await (const v of later()) got.push(v); console.log(got.join(), all(fs));
