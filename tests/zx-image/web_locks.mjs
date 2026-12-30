// navigator.locks and the Storage class. The expected text follows the standards: the
// Node of the other tests has no locks.
const m = navigator.locks,
  name = "x";
const s = sessionStorage;
s.setItem("a", "1");
console.log(
  s instanceof Storage,
  String(s),
  Object.getPrototypeOf(s) === Storage.prototype,
  s.constructor === Storage,
  s.length,
  s.key(0),
  s.getItem("a"),
  s.a,
  s.getItem("q"),
  s.hasOwnProperty("a"),
  "getItem" in s
);
s.getItem2 = 5;
console.log(
  s.getItem2,
  s.length,
  typeof s.setItem,
  s.setItem === Storage.prototype.setItem
);
const descriptor = Object.getOwnPropertyDescriptor(s, "a");
console.log(
  descriptor.value,
  descriptor.writable,
  descriptor.enumerable,
  descriptor.configurable
);
s.setItem("getItem", "shadow");
s.setItem("length", "hidden");
console.log(
  s.hasOwnProperty("getItem"),
  s.hasOwnProperty("length"),
  s.getItem("getItem"),
  Object.keys(s).sort().join(",")
);
console.log(delete s.a, s.hasOwnProperty("a"), s.getItem("a"));
s.clear();
console.log(s.length, s.hasOwnProperty("getItem2"));
try {
  Storage.prototype.getItem.call({}, "a");
} catch (e) {
  console.log(e.name);
}
console.log(m.constructor.name, String(m), m instanceof LockManager);
console.log(await m.request(name, (l) => l.name + "-" + l.mode));
await m.request(name, { mode: "shared" }, async (l) => {
  console.log(String(l), l.mode);
  const q = await m.query();
  console.log(
    q.held.length,
    q.held[0].name,
    q.held[0].clientId.length > 0,
    q.pending.length
  );
  console.log(await m.request(name, { mode: "shared" }, () => "both"));
  console.log(await m.request(name, { ifAvailable: true }, (l) => l === null));
});
let queued;
await m.request(name, async () => {
  queued = m.request(name, (l) => l.mode);
  const q = await m.query();
  console.log(q.pending.length, q.pending[0].name === name);
});
console.log(await queued);
const c = new AbortController();
const order = [];
const first = m.request(
  name,
  () =>
    new Promise((r) =>
      setTimeout(() => {
        order.push("first");
        r(1);
      }, 20)
    )
);
const gone = m
  .request(name, { signal: c.signal }, () => order.push("gone"))
  .catch((e) => order.push(e.name));
const after = m.request(name, () => {
  order.push("after");
});
c.abort();
await Promise.all([first, gone, after]);
console.log(order.join());
await m
  .request(name, () => {
    throw new RangeError("mine");
  })
  .catch((e) => console.log(e.name));
const broken = m.request(name, () => new Promise(() => {})).catch((e) => e.name);
console.log(await m.request(name, { steal: true }, (l) => l.mode), await broken);
for (const o of [
  { steal: true, mode: "shared" },
  { steal: true, ifAvailable: true },
  { mode: "odd" },
  { signal: c.signal }
]) {
  await m.request(name, o, () => 1).catch((e) => console.log(e.name));
}
await m.request("-a", () => 1).catch((e) => console.log(e.name));
console.log((await m.query()).held.length);
