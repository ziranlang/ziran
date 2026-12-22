const log = (...a) => console.log(...a);
const res = (n, f) => ({
  n,
  [Symbol.dispose]() {
    log("dispose", n);
    if (f) throw new Error(n);
  }
});
const ares = (n, f) => ({
  n,
  async [Symbol.asyncDispose]() {
    log("async start", n);
    await null;
    log("async end", n);
    if (f) throw new Error(n);
  }
});
{
  using a = res("a"),
    b = res("b");
  using c = null;
  log("body", a.n, b.n, c);
}
try {
  using a = res("e1", 1);
  using b = res("e2", 1);
  throw new Error("body");
} catch (e) {
  log(
    e.name,
    e.error.message,
    e.suppressed.name,
    e.suppressed.error.message,
    e.suppressed.suppressed.message
  );
}
const s = new DisposableStack();
s.use(res("u"));
log(
  s.adopt(5, (v) => log("adopt", v)),
  s.defer(() => log("defer")),
  s.disposed
);
const m = s.move();
log(s.disposed, m.disposed, m instanceof DisposableStack);
m.dispose();
m.dispose();
log(m.disposed);
for (const f of [
  () => s.use(res("x")),
  () => DisposableStack(),
  () => new DisposableStack().use({}),
  () => new DisposableStack().defer(1),
  () => DisposableStack.prototype.use.call({}, null)
])
  try {
    f();
  } catch (e) {
    log(e.name);
  }
class Sub extends DisposableStack {
  hi() {
    return "hi";
  }
}
const sub = new Sub();
log(
  sub.hi(),
  sub instanceof Sub,
  sub.move() instanceof Sub,
  Object.prototype.toString.call(sub)
);
log(
  DisposableStack.name,
  DisposableStack.length,
  DisposableStack.prototype.dispose === DisposableStack.prototype[Symbol.dispose],
  globalThis.DisposableStack === DisposableStack
);
(async () => {
  {
    await using a = ares("A");
    await using b = res("B");
    using c = res("C");
    await using d = null;
    log("async body");
  }
  log("after");
  try {
    await using a = ares("E1", 1);
    await using b = res("E2", 1);
    throw new Error("body");
  } catch (e) {
    log(
      e.name,
      e.error.message,
      e.suppressed.error.message,
      e.suppressed.suppressed.message
    );
  }
  const t = new AsyncDisposableStack();
  t.use(ares("T"));
  t.adopt(1, async (v) => log("adopt", v));
  t.defer(() => log("defer"));
  const p = t.disposeAsync();
  log(t.disposed, p instanceof Promise);
  log(await p, await t.disposeAsync());
  for await (await using x of [ares("L1"), ares("L2")]) log("loop", x.n);
  await AsyncDisposableStack.prototype.disposeAsync.call({}).catch((e) => log(e.name));
})();
