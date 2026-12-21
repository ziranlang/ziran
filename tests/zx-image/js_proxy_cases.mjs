// Proxy behavior shared by the ZX fixture and the Node reference. Every
// line is a value or the constructor name of a thrown error.
function attempt(fn) {
  try {
    return fn();
  } catch (error) {
    return error instanceof TypeError
      ? "TypeError"
      : error instanceof RangeError
        ? "RangeError"
        : "Error " + String(error && error.message);
  }
}

function show(value) {
  if (typeof value === "symbol") {
    return value.toString();
  }
  if (Array.isArray(value)) {
    return "[" + value.map(show).join(",") + "]";
  }
  if (value && typeof value === "object") {
    const parts = [];
    for (const key of [
      "value",
      "writable",
      "get",
      "set",
      "enumerable",
      "configurable"
    ]) {
      if (key in value) {
        const item = value[key];
        parts.push(key + ":" + (typeof item === "function" ? "fn" : show(item)));
      }
    }
    return "{" + parts.join(",") + "}";
  }
  return typeof value + ":" + String(value);
}

const NAMES = [
  "get",
  "set",
  "has",
  "deleteProperty",
  "defineProperty",
  "getOwnPropertyDescriptor",
  "ownKeys",
  "getPrototypeOf",
  "setPrototypeOf",
  "isExtensible",
  "preventExtensions",
  "apply",
  "construct"
];

export function cases(P, print) {
  const log = [];
  const flush = () => {
    print(log.join(";"));
    log.length = 0;
  };
  const logging = () => {
    const handler = {};
    for (const name of NAMES) {
      handler[name] = function (...args) {
        log.push(name);
        return Reflect[name](...args);
      };
    }
    return handler;
  };

  // The constructor itself.
  print(typeof P + " " + P.name + " " + P.length + " " + Object.hasOwn(P, "prototype"));
  print(Object.getPrototypeOf(P) === Function.prototype);
  print(show(Object.getOwnPropertyDescriptor(P, "revocable")));
  print(attempt(() => P({}, {})));
  print(attempt(() => new P(1, {})));
  print(attempt(() => new P({}, null)));
  print(attempt(() => new P({}, "handler")));
  print(typeof new P({}, {}) + " " + typeof new P(function () {}, {}));

  // Forwarding without traps.
  const target = { a: 1 };
  const plain = new P(target, {});
  plain.b = 2;
  print(plain.a + " " + target.b + " " + ("a" in plain) + " " + delete plain.a);
  print(
    show(Object.keys(plain)) + " " + show(Object.getOwnPropertyDescriptor(plain, "b"))
  );
  print(Object.getPrototypeOf(plain) === Object.prototype);
  print(Object.isExtensible(plain));
  Object.defineProperty(plain, "c", { value: 3, enumerable: true });
  print(show(Object.getOwnPropertyDescriptor(target, "c")));

  // Each operation reaches exactly the matching trap.
  const traced = new P({ x: 1 }, logging());
  traced.x;
  flush();
  traced.y = 2;
  flush();
  "x" in traced;
  flush();
  delete traced.y;
  flush();
  Object.defineProperty(traced, "z", { value: 1, configurable: true });
  flush();
  Object.getOwnPropertyDescriptor(traced, "z");
  flush();
  Reflect.ownKeys(traced);
  flush();
  Object.getPrototypeOf(traced);
  flush();
  Object.setPrototypeOf(traced, {});
  flush();
  Object.isExtensible(traced);
  flush();
  print(show(Object.keys(traced)));
  flush();
  const callable = new P(function (a, b) {
    return [this === undefined ? "undefined" : typeof this, a, b];
  }, logging());
  print(show(callable(1, 2)));
  flush();
  print(show(callable.call("self", 3)));
  flush();
  print(typeof new callable(4));
  flush();
  Object.preventExtensions(traced);
  flush();

  // Trap arguments and receivers.
  let seen;
  const recording = new P(
    {},
    {
      get(t, key, receiver) {
        seen = [typeof key, receiver === recording];
        return 7;
      },
      apply(t, self, list) {
        seen = [self, Array.isArray(list), list.length];
        return list;
      }
    }
  );
  print(recording.prop + " " + show(seen));
  const inheriting = Object.create(recording);
  print(inheriting.prop + " " + show(seen));
  print(recording[5] + " " + show(seen));
  const applied = new P(function () {}, {
    apply(t, self, list) {
      seen = [self, Array.isArray(list), list.length];
      return 9;
    }
  });
  print(applied.call("me", 1, 2) + " " + show(seen));

  // Invariants.
  const fixed = Object.defineProperty({}, "k", { value: 1 });
  print(attempt(() => new P(fixed, { get: () => 2 }).k));
  print(new P(fixed, { get: () => 1 }).k);
  print(attempt(() => "k" in new P(fixed, { has: () => false })));
  print(attempt(() => delete new P(fixed, { deleteProperty: () => true }).k));
  print(attempt(() => Reflect.ownKeys(new P(fixed, { ownKeys: () => [] }))));
  print(attempt(() => Reflect.ownKeys(new P({}, { ownKeys: () => ["a", "a"] }))));
  print(attempt(() => Reflect.ownKeys(new P({}, { ownKeys: () => [1] }))));
  print(attempt(() => Reflect.ownKeys(new P({}, { ownKeys: () => 1 }))));
  print(show(Reflect.ownKeys(new P({}, { ownKeys: () => ["b", Symbol.iterator] }))));
  print(
    attempt(() =>
      Object.getOwnPropertyDescriptor(
        new P(
          { k: 1 },
          { getOwnPropertyDescriptor: () => ({ value: 1, configurable: false }) }
        ),
        "k"
      )
    )
  );
  print(
    show(
      Object.getOwnPropertyDescriptor(
        new P(
          {},
          { getOwnPropertyDescriptor: () => ({ value: 5, configurable: true }) }
        ),
        "k"
      )
    )
  );
  print(
    attempt(() =>
      Object.getOwnPropertyDescriptor(
        new P({}, { getOwnPropertyDescriptor: () => 1 }),
        "k"
      )
    )
  );
  const sealed = Object.preventExtensions({});
  print(
    attempt(() =>
      Object.defineProperty(new P(sealed, { defineProperty: () => true }), "n", {
        value: 1
      })
    )
  );
  print(
    show(
      Reflect.defineProperty(new P({}, { defineProperty: () => false }), "n", {
        value: 1
      })
    )
  );
  print(attempt(() => Object.isExtensible(new P({}, { isExtensible: () => false }))));
  print(
    attempt(() =>
      Object.preventExtensions(new P({}, { preventExtensions: () => true }))
    )
  );
  print(
    attempt(() =>
      Object.getPrototypeOf(new P(sealed, { getPrototypeOf: () => Array.prototype }))
    )
  );
  print(attempt(() => Object.getPrototypeOf(new P({}, { getPrototypeOf: () => 1 }))));
  print(Object.getPrototypeOf(new P({}, { getPrototypeOf: () => null })));
  print(attempt(() => new new P(function () {}, { construct: () => 1 })()));
  print(attempt(() => new new P(() => 1, {})()));
  print(attempt(() => new P({}, { get: 1 }).x));
  print(new P({ x: 4 }, { get: null }).x);

  // Revocation.
  const pair = P.revocable({ v: 1 }, {});
  print(pair.proxy.v + " " + pair.revoke.name.length + " " + pair.revoke.length);
  print(show(Object.keys(pair)));
  pair.revoke();
  pair.revoke();
  print(attempt(() => pair.proxy.v));
  print(attempt(() => Object.keys(pair.proxy)));
  print(attempt(() => Array.isArray(pair.proxy)));
  print(attempt(() => P.revocable(1, {})));

  // IsArray looks through nested proxies.
  print(Array.isArray(new P([], {})) + " " + Array.isArray(new P(new P([], {}), {})));
  print(Array.isArray(new P({}, {})));
  print(Object.prototype.toString.call(new P([], {})));
}
