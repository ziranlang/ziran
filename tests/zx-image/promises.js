// Promises in order, by constructor and through every combinator; Node gives the expected text.
const out = [];
const log = (...a) =>
  out.push(
    a
      .map((x) =>
        x instanceof Error
          ? x.constructor.name + ":" + x.message
          : typeof x === "object" && x
            ? JSON.stringify(x)
            : String(x)
      )
      .join(" ")
  );
const wait = (n) => {
  let p = Promise.resolve();
  while (n--) {
    p = p.then(() => {});
  }
  return p;
};

async function main() {
  log("species", Promise[Symbol.species] === Promise);
  await new Promise((ok, no) => {
    ok({
      then(a) {
        log("then called");
        a(7);
      }
    });
    throw new Error("ignored");
  }).then(
    (v) => log("ok wins", v),
    (e) => log("bad", e)
  );
  await new Promise((ok, no) => {
    no(1);
    ok(2);
  }).catch((v) => log("first counts", v));
  await Promise.all([
    1,
    Promise.resolve(2),
    {
      then(a) {
        a(3);
      }
    }
  ]).then((v) => log("all", v));
  await Promise.all([]).then((v) => log("all empty", v));
  await Promise.all([
    1,
    Promise.reject(new Error("x")),
    wait(3).then(() => {
      throw 1;
    })
  ]).catch((e) => log("all fails", e));
  await Promise.allSettled([1, Promise.reject(2)]).then((v) => log("settled", v));
  await Promise.any([Promise.reject(1), wait(2).then(() => 5)]).then((v) =>
    log("any", v)
  );
  await Promise.any([Promise.reject(1), Promise.reject(2)]).catch((e) =>
    log("any fails", e, e.errors, e instanceof AggregateError)
  );
  await Promise.any([]).catch((e) => log("any empty", e.errors));
  await Promise.race([wait(5).then(() => "slow"), wait(1).then(() => "fast")]).then(
    (v) => log("race", v)
  );
  const r = Promise.withResolvers();
  log("resolvers", Object.keys(r), r.resolve.length, r.reject.name === "");
  r.resolve(4);
  log("resolved", await r.promise);
  const p = Promise.resolve(3);
  log("same", Promise.resolve(p) === p, (await p) === 3);
  const f = await p.finally(() => 9).then((v) => v);
  log("finally keeps", f);
  await p
    .finally(() => {
      throw new Error("from finally");
    })
    .catch((e) => log("finally throws", e));
  await Promise.reject(1)
    .finally(() => 2)
    .catch((e) => log("finally passes", e));
  let closed = 0;
  const iter = {
    [Symbol.iterator]() {
      let i = 0;
      return {
        next: () => ({ value: i++, done: i > 3 }),
        return() {
          closed++;
          return {};
        }
      };
    }
  };
  log("iterable", await Promise.all(iter), closed);
  const saved = Promise.resolve;
  Promise.resolve = () => {
    throw new Error("replaced");
  };
  await Promise.all(iter).catch((e) => log("closes", e, closed));
  Promise.resolve = saved;
  await Promise.all(5).catch((e) => log("not iterable", e.constructor.name));
  const self = Promise.withResolvers();
  self.resolve(self.promise);
  await self.promise.catch((e) => log("self", e.constructor.name));
  await Promise.resolve()
    .then(null, undefined)
    .then(() => log("no handlers"));
  const getter = {
    get then() {
      throw new Error("getter");
    }
  };
  await (async () => {
    try {
      return getter;
    } catch {
      return "wrong";
    } finally {
      log("finally first");
    }
  })().catch((e) => log("outside catch", e));
  try {
    await getter;
  } catch (e) {
    log("await getter", e);
  }
  log(
    "thenable",
    await {
      then(a) {
        a("t");
      }
    }
  );
  const inner = Promise.resolve("in");
  const fn = async () => inner;
  log("return promise", await fn(), fn() !== inner);
  for await (const x of [1, Promise.resolve(2)]) {
    log("for await", x);
  }
  async function* gen() {
    yield 1;
    yield Promise.resolve(2);
    return 3;
  }
  for await (const x of gen()) {
    log("gen", x);
  }
  const g = gen();
  log("gen steps", await Promise.all([g.next(), g.next(), g.next(), g.next()]));
  class T {
    async m() {
      return this.v;
    }
    v = 6;
    static async s() {
      return new T().m();
    }
  }
  log("methods", await new T().m(), await T.s());
  log(
    "toString",
    String(Promise.resolve()),
    Object.prototype.toString.call(p),
    Promise.prototype.constructor === Promise
  );
  try {
    Promise.prototype.then.call({}, () => {});
  } catch (e) {
    log("receiver", e.constructor.name);
  }
  try {
    Promise.resolve.call(undefined, 1);
  } catch (e) {
    log("static receiver", e.constructor.name);
  }
  log(
    "catch generic",
    Promise.prototype.catch.call(
      {
        then(a, b) {
          return [a, typeof b];
        }
      },
      () => {}
    )
  );
  const own = Promise.resolve(1);
  own.constructor = { [Symbol.species]: null };
  log("species null", own.then(() => {}) instanceof Promise);
  const bad = Promise.resolve(1);
  bad.constructor = 1;
  try {
    bad.then(() => {});
  } catch (e) {
    log("constructor", e.constructor.name);
  }
}

function shape() {
  function target(name) {
    return new Proxy(function () {}, {
      get(t, k, r) {
        out.push(name + ":" + String(k));
        return Reflect.get(t, k, r);
      }
    });
  }
  function F() {
    this.y = 1;
  }
  for (const [name, make, args] of [
    ["F", F, []],
    ["P", Promise, [() => {}]],
    ["bad", Promise, [1]]
  ]) {
    try {
      const v = Reflect.construct(make, args, target(name));
      out.push(name + " ok " + (v instanceof make));
    } catch (e) {
      out.push(name + " " + e.constructor.name);
    }
  }
  const p = Promise.resolve(1);
  const newer = ["try", "allKeyed", "allSettledKeyed"];
  out.push(
    Object.getOwnPropertyNames(Promise)
      .filter((name) => !newer.includes(name))
      .sort()
      .join(",")
  );
  out.push(Reflect.ownKeys(Promise.prototype).map(String).join(","));
  for (const k of ["length", "name", "prototype", "resolve", Symbol.species]) {
    const d = Object.getOwnPropertyDescriptor(Promise, k);
    out.push(
      String(k) + " " + d.writable + d.enumerable + d.configurable + typeof d.get
    );
  }
  out.push(
    Object.prototype.toString.call(p),
    typeof Promise,
    String(Promise.prototype.then.length + Promise.length)
  );
  try {
    Promise(() => {});
  } catch (e) {
    out.push(e.constructor.name);
  }
  try {
    Promise.call(p, () => {});
  } catch (e) {
    out.push(e.constructor.name);
  }
  let k;
  new Promise(function (a, b) {
    "use strict";
    k = [typeof this, a.name, a.length, b.length, "prototype" in a, arguments.length];
  });
  out.push(k.join());
}

async function subclass() {
  class P extends Promise {
    constructor(run) {
      super(run);
      this.tag = "mine";
    }
    static then(ok) {
      ok("static then");
    }
    twice() {
      return this.then((v) => v * 2);
    }
  }
  const p = new P((ok) => ok(21));
  log(p instanceof P, p instanceof Promise, p.tag, p.constructor === P);
  const q = p.twice();
  log(q instanceof P, q.tag);
  q.then((v) => log("value", v));
  const own = Promise.resolve(1);
  own.extra = 5;
  log(own.extra, Object.keys(own).join());
  Object.setPrototypeOf(own, P.prototype);
  log(own instanceof P, typeof own.twice);
  async function f() {
    try {
      return {
        get then() {
          throw new Error("getter");
        }
      };
    } catch (e) {
      log("wrongly caught");
    } finally {
      log("finally first");
    }
  }
  f().then(
    () => log("no"),
    (e) => log("rejected", e.message)
  );
  (async () => {
    log("await class", await P);
  })();
  await wait(20);
}

const order = [];
(async () => {
  order.push(1);
  await null;
  order.push(4);
  await Promise.resolve();
  order.push(7);
})();
Promise.resolve()
  .then(() => order.push(5))
  .then(() => order.push(8));
(async () => {
  order.push(2);
  const x = await (async () => Promise.resolve("r"))();
  order.push(x);
})();
order.push(3);
shape();
subclass()
  .then(main)
  .then(
    () => {
      out.push(order.join());
      console.log(out.join("\n"));
    },
    (e) => console.log(out.join("\n") + "\nFAILED " + e)
  );
