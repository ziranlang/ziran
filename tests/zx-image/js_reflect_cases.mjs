// Reflect behavior shared by the ZX fixture and the Node reference. Every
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

export function cases(R, print) {
  const log = [];
  const keyed = (name) => ({
    toString() {
      log.push("toString " + name);
      return name;
    },
    valueOf() {
      log.push("valueOf " + name);
      return 0;
    }
  });
  const flush = () => {
    print(log.join(";"));
    log.length = 0;
  };

  // Namespace shape and metadata.
  print(
    R.ownKeys(R)
      .map((key) => String(key))
      .join(",")
  );
  for (const key of R.ownKeys(R)) {
    const desc = Object.getOwnPropertyDescriptor(R, key);
    const value = desc.value;
    print(
      String(key) +
        " " +
        (typeof value === "function" ? value.name + "/" + value.length : value) +
        " " +
        desc.writable +
        desc.enumerable +
        desc.configurable
    );
    if (typeof value === "function") {
      print(attempt(() => new value()));
      print(Object.hasOwn(value, "prototype"));
    }
  }
  print(Object.prototype.toString.call(R));
  print(Object.getPrototypeOf(R) === Object.prototype);

  // Every method except apply and construct requires an object target.
  const unary = ["getPrototypeOf", "isExtensible", "ownKeys", "preventExtensions"];
  const keyedMethods = ["get", "has", "deleteProperty", "getOwnPropertyDescriptor"];
  for (const target of [undefined, null, 1, "text", true, Symbol("s"), 10n]) {
    const results = [];
    for (const name of unary) {
      results.push(attempt(() => R[name](target)));
    }
    for (const name of keyedMethods) {
      results.push(attempt(() => R[name](target, keyed("k"))));
    }
    results.push(attempt(() => R.set(target, keyed("k"), 1)));
    results.push(attempt(() => R.defineProperty(target, keyed("k"), { value: 1 })));
    results.push(attempt(() => R.setPrototypeOf(target, null)));
    print(results.join(","));
  }
  flush();

  // ToPropertyKey happens once, with the string hint first.
  const base = { k: 1, 0: "zero" };
  print(show(R.get(base, keyed("k"))));
  flush();
  print(show(R.get(base, { valueOf: () => 0, toString: undefined })));
  const exotic = {
    [Symbol.toPrimitive](hint) {
      log.push("hint " + hint);
      return "k";
    }
  };
  print(show(R.has(base, exotic)));
  flush();
  print(attempt(() => R.get(base, { [Symbol.toPrimitive]: () => ({}) })));
  const sym = Symbol("key");
  base[sym] = "symbolic";
  print(show(R.get(base, sym)));
  print(show(R.get(base, 0)));
  print(show(R.get([4, 5, 6], 1.0)));
  print(show(R.get([4, 5, 6], "length")));

  // Receivers for accessors, defaults and inherited values.
  const accessor = {
    get value() {
      return this === accessor ? "self" : this === undefined ? "none" : this.tag;
    },
    set value(v) {
      this.written = v;
    }
  };
  print(show(R.get(accessor, "value")));
  print(show(R.get(accessor, "value", { tag: "receiver" })));
  print(show(R.get(accessor, "value", undefined)));
  const child = Object.create({ inherited: 7 });
  print(show(R.get(child, "inherited")));
  print(show(R.get(child, "missing")));

  const receiver = {};
  print(show(R.set(accessor, "value", 9, receiver)));
  print(show(receiver.written));
  print(show(R.set({}, "x", 1, receiver)));
  print(show(receiver.x));
  const frozen = Object.freeze({ fixed: 1 });
  print(show(R.set(frozen, "fixed", 2)));
  print(show(R.set(frozen, "fresh", 2)));
  print(show(R.set({}, "x", 1, 5)));
  const readonly = Object.defineProperty({}, "ro", { value: 1 });
  print(show(R.set(Object.create(readonly), "ro", 2)));
  const array = [1, 2, 3];
  print(show(R.set(array, "length", 1)));
  print(show(array.length));
  print(show(R.set(array, 5, "five")));
  print(show(array.length));

  print(show(R.has(child, "inherited")));
  print(show(R.has(child, "absent")));
  print(show(R.has([1], 0)));
  print(show(R.has([1], "length")));
  print(show(R.has(base, sym)));

  // Property definition reports success instead of throwing.
  const defined = {};
  print(show(R.defineProperty(defined, "a", { value: 1 })));
  print(show(R.defineProperty(defined, "a", { value: 2 })));
  print(show(R.defineProperty(defined, "a", { value: 1 })));
  print(show(R.getOwnPropertyDescriptor(defined, "a")));
  print(attempt(() => R.defineProperty(defined, "b", 1)));
  print(attempt(() => R.defineProperty(defined, "b")));
  print(attempt(() => R.defineProperty(defined, "b", { get: 1 })));
  const ordered = {
    get enumerable() {
      log.push("enumerable");
      return true;
    },
    get value() {
      log.push("value");
      return 3;
    }
  };
  print(show(R.defineProperty(defined, keyed("c"), ordered)));
  flush();
  print(show(R.getOwnPropertyDescriptor(defined, "c")));
  print(show(R.defineProperty(Object.preventExtensions({}), "x", { value: 1 })));
  print(attempt(() => R.defineProperty([], "length", { value: -1 })));
  print(show(R.getOwnPropertyDescriptor(accessor, "value")));
  print(show(R.getOwnPropertyDescriptor(child, "inherited")));
  print(show(R.getOwnPropertyDescriptor([1], "length")));

  print(show(R.deleteProperty(defined, "a")));
  print(show(R.deleteProperty(defined, "c")));
  print(show(R.deleteProperty(defined, "missing")));
  print(show(R.deleteProperty([1, 2], "length")));
  print(show(R.deleteProperty(Object.freeze({ z: 1 }), "z")));

  // Prototypes and extensibility.
  const proto = {};
  const object = {};
  print(show(R.getPrototypeOf(object) === Object.prototype));
  print(show(R.setPrototypeOf(object, proto)));
  print(show(R.getPrototypeOf(object) === proto));
  print(show(R.setPrototypeOf(proto, object)));
  print(show(R.setPrototypeOf(object, null)));
  print(show(R.getPrototypeOf(object)));
  print(attempt(() => R.setPrototypeOf(object, 1)));
  print(attempt(() => R.setPrototypeOf(object)));
  const sealed = Object.preventExtensions({});
  print(show(R.setPrototypeOf(sealed, proto)));
  print(show(R.setPrototypeOf(sealed, Object.prototype)));
  print(show(R.isExtensible(sealed)));
  print(show(R.isExtensible({})));
  const closing = {};
  print(show(R.preventExtensions(closing)));
  print(show(R.isExtensible(closing)));
  print(show(R.preventExtensions(closing)));

  // Own keys: integer keys ascending, then strings and symbols in order.
  const keys = { b: 1, 2: 1, a: 1, 1: 1, [sym]: 1 };
  keys[Symbol.iterator] = 1;
  print(show(R.ownKeys(keys)));
  print(show(R.ownKeys([7, 8])));
  print(show(R.ownKeys(function named(a, b) {}).sort()));
  const listed = R.ownKeys({});
  listed.push("mutable");
  print(show(listed));

  // apply converts its array-like once, through ordinary property reads.
  function collect(...values) {
    return show(this) + " " + show(values);
  }
  print(R.apply(collect, "this", [1, 2]));
  print(R.apply(collect, undefined, { length: "2", 0: "a", 1: "b", 2: "c" }));
  print(R.apply(collect, null, { length: 2.7, 0: 1, 1: 2 }));
  print(R.apply(collect, null, { length: -1, 0: 1 }));
  print(R.apply(collect, null, { length: NaN }));
  print(attempt(() => R.apply(collect, null, "ignored")));
  const tracked = {
    get length() {
      log.push("length");
      return 2;
    },
    get 0() {
      log.push("0");
      return "x";
    },
    get 1() {
      log.push("1");
      return "y";
    }
  };
  print(R.apply(collect, null, tracked));
  flush();
  const holes = [1, , 3];
  print(R.apply(collect, null, holes));
  print(attempt(() => R.apply(collect, null)));
  print(attempt(() => R.apply(collect, null, 5)));
  print(attempt(() => R.apply({}, null, [])));
  print(attempt(() => R.apply(1, null, [])));
  print(attempt(() => R.apply(collect, null, { length: 2 ** 32 })));
  print(
    attempt(() =>
      R.apply(collect, null, {
        length: 2 ** 32,
        get 0() {
          throw TypeError("first");
        }
      })
    )
  );
  print(attempt(() => R.apply(collect, null, { length: Symbol() })));
  print(R.apply(Math.max, Math, [1, 5, 3]));
  print(R.apply(String.prototype.slice, "portable", [1, 4]));

  // construct checks both constructors before reading the argument list.
  class Base {
    constructor(...values) {
      this.values = values;
      this.target =
        new.target === Base ? "Base" : new.target === Derived ? "Derived" : "other";
    }
  }
  class Derived extends Base {}
  function Plain(a) {
    this.a = a;
  }
  Plain.prototype.kind = "plain";
  const built = R.construct(Base, [1, 2]);
  print(show(built.values) + " " + built.target + " " + (built instanceof Base));
  const derived = R.construct(Base, ["d"], Derived);
  print(
    show(derived.values) + " " + derived.target + " " + (derived instanceof Derived)
  );
  const plain = R.construct(Plain, ["p"], Derived);
  print(plain.a + " " + (plain instanceof Derived) + " " + plain.kind);
  print(R.construct(Date, [0]).getTime());
  print(R.construct(Array, [3]).length);
  print(show(R.construct(Array, ["a", "b"])));
  print(R.construct(Error, ["message"]).message);
  print(R.construct(Map, [[[1, 2]]]).get(1));
  print(attempt(() => R.construct(Base, [], undefined)));
  print(attempt(() => R.construct(() => 1, [])));
  print(attempt(() => R.construct({ method() {} }.method, [])));
  print(attempt(() => R.construct(Base, [], () => 1)));
  print(attempt(() => R.construct(Base)));
  print(attempt(() => R.construct(Base, 1)));
  print(attempt(() => R.construct(Math.max, [])));
  print(attempt(() => R.construct(Symbol, [])));
  const orderTarget = {
    get length() {
      log.push("list");
      return 0;
    }
  };
  print(attempt(() => R.construct(1, orderTarget)));
  print(attempt(() => R.construct(Base, orderTarget, 1)));
  flush();
  print(R.construct(Base, orderTarget).values.length);
  flush();

  // Proxies observe exactly one matching trap per operation.
  const traps = {};
  for (const name of [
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
  ]) {
    traps[name] = function (...args) {
      log.push(name);
      return R[name](...args);
    };
  }
  const proxied = new Proxy({ p: 1 }, traps);
  print(show(R.get(proxied, "p")));
  print(show(R.set(proxied, "q", 2)));
  print(show(R.has(proxied, "q")));
  print(show(R.deleteProperty(proxied, "q")));
  print(show(R.defineProperty(proxied, "r", { value: 3, configurable: true })));
  print(show(R.getOwnPropertyDescriptor(proxied, "r")));
  print(show(R.ownKeys(proxied)));
  print(show(R.getPrototypeOf(proxied) === Object.prototype));
  print(show(R.setPrototypeOf(proxied, null)));
  print(show(R.isExtensible(proxied)));
  print(show(R.preventExtensions(proxied)));
  flush();
  const callable = new Proxy(function (a) {
    return a * 2;
  }, traps);
  print(R.apply(callable, null, [21]));
  print(typeof R.construct(callable, []));
  flush();
  const refusing = new Proxy(
    {},
    {
      set: () => false,
      defineProperty: () => false,
      deleteProperty: () => false
    }
  );
  print(show(R.set(refusing, "x", 1)));
  print(show(R.defineProperty(refusing, "x", { value: 1 })));
  print(show(R.deleteProperty(refusing, "x")));
  const revocable = Proxy.revocable({}, {});
  revocable.revoke();
  print(attempt(() => R.get(revocable.proxy, "x")));
  print(attempt(() => R.ownKeys(revocable.proxy)));
}
