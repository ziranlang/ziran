const log = (...a) => console.log(...a);
async function* gen() {
  yield 1;
  yield Promise.resolve(2);
  yield 3;
}
class Mine {
  constructor(...a) {
    this.args = a.length;
  }
}
(async () => {
  log(
    await Array.fromAsync([
      1,
      Promise.resolve(2),
      {
        then(ok) {
          ok(3);
        }
      }
    ])
  );
  log(await Array.fromAsync(gen(), async (x, i) => x * 10 + i));
  log(await Array.fromAsync({ length: 3, 0: "a", 1: Promise.resolve("b") }));
  log(await Array.fromAsync("hey"));
  log(
    await Array.fromAsync(
      new Set([1, 2]),
      function (x) {
        return x + this.add;
      },
      { add: 5 }
    )
  );
  const m = await Array.fromAsync.call(Mine, [7, 8]);
  log(m instanceof Mine, m.args, m.length, m[1]);
  let closed = 0;
  const it = {
    [Symbol.iterator]() {
      return {
        next: () => ({ value: 1, done: false }),
        return() {
          closed++;
          return {};
        }
      };
    }
  };
  await Array.fromAsync(it, () => {
    throw new Error("map");
  }).catch((e) => log(e.message, closed));
  await Array.fromAsync([1, Promise.reject(new Error("item"))]).catch((e) =>
    log(e.message)
  );
  await Array.fromAsync(null).catch((e) => log(e.constructor.name));
  await Array.fromAsync([], 5).catch((e) => log(e.constructor.name));
  log(
    Array.fromAsync.name,
    Array.fromAsync.length,
    "prototype" in Array.fromAsync,
    Array.fromAsync === Array["fromAsync"],
    Array.fromAsync([]) instanceof Promise
  );
})();
