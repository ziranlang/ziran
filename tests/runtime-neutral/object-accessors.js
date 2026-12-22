export function main() {
  const out = [];
  const proto = Object.prototype;
  const names = [
    "__defineGetter__",
    "__defineSetter__",
    "__lookupGetter__",
    "__lookupSetter__"
  ];
  for (const name of names) {
    const method = proto[name];
    const descriptor = Object.getOwnPropertyDescriptor(proto, name);
    out.push(
      [
        method.name,
        method.length,
        descriptor.enumerable,
        descriptor.writable,
        descriptor.configurable
      ].join(":")
    );
    try {
      new method();
      out.push("constructible");
    } catch (error) {
      out.push(error instanceof TypeError);
    }
  }

  const get = function () {
    return this.value;
  };
  const set = function (value) {
    this.value = value;
  };
  const object = { value: 7 };
  out.push(object.__defineGetter__("x", get) === undefined);
  out.push(object.__defineSetter__("x", set) === undefined);
  out.push(object.x);
  object.x = 9;
  out.push(
    object.value,
    object.__lookupGetter__("x") === get,
    object.__lookupSetter__("x") === set
  );
  const desc = Object.getOwnPropertyDescriptor(object, "x");
  out.push(desc.enumerable, desc.configurable, desc.get === get, desc.set === set);
  const child = Object.create(object);
  out.push(child.__lookupGetter__("x") === get, child.__lookupSetter__("x") === set);
  Object.defineProperty(child, "x", { value: 3 });
  out.push(
    child.__lookupGetter__("x") === undefined,
    child.__lookupSetter__("x") === undefined
  );

  const symbol = Symbol("key");
  const events = [];
  const key = {
    [Symbol.toPrimitive](hint) {
      events.push(hint);
      return symbol;
    }
  };
  proto.__defineGetter__.call(object, key, get);
  out.push(proto.__lookupGetter__.apply(object, [key]) === get, events.join(","));
  const detached = Reflect.get(proto, "__lookupSetter__");
  out.push(detached.call(object, "x") === set);

  for (const name of names) {
    for (const receiver of [null, undefined]) {
      const before = events.length;
      try {
        proto[name].call(receiver, key, get);
        out.push("accepted-null");
      } catch (error) {
        out.push(error instanceof TypeError, events.length === before);
      }
    }
  }
  // Primitive receivers are boxed before descriptor lookup.
  out.push(proto.__lookupGetter__.call("abc", "length") === undefined);
  Number.prototype.__defineGetter__(symbol, get);
  out.push(proto.__lookupGetter__.call(3, symbol) === get);
  delete Number.prototype[symbol];

  const order = [];
  const parent = Object.create(null);
  Object.defineProperty(parent, "key", { get, set });
  const proxy = new Proxy(Object.create(parent), {
    getOwnPropertyDescriptor(target, name) {
      order.push("own:" + name);
      return Reflect.getOwnPropertyDescriptor(target, name);
    },
    getPrototypeOf(target) {
      order.push("proto");
      return Reflect.getPrototypeOf(target);
    }
  });
  out.push(proto.__lookupGetter__.call(proxy, "key") === get, order.join(","));
  const defined = new Proxy(
    {},
    {
      defineProperty(target, name, descriptor) {
        out.push(
          name,
          descriptor.get === get,
          descriptor.enumerable,
          descriptor.configurable
        );
        return Reflect.defineProperty(target, name, descriptor);
      }
    }
  );
  proto.__defineGetter__.call(defined, "key", get);
  const frozen = Object.freeze({});
  try {
    proto.__defineSetter__.call(frozen, "x", set);
    out.push("accepted-frozen");
  } catch (error) {
    out.push(error instanceof TypeError);
  }

  const coercions = [];
  const badKey = {
    [Symbol.toPrimitive]() {
      coercions.push("key");
      return "x";
    }
  };
  try {
    proto.__defineGetter__.call({}, badKey, 3);
    out.push("accepted-callback");
  } catch (error) {
    out.push(error instanceof TypeError, coercions.join(","));
  }

  const poison = Object.create(null);
  poison.value = get;
  poison.configurable = true;
  Object.defineProperty(proto, "get", poison);
  out.push(proto.__lookupGetter__.call({ x: 1 }, "x") === undefined);
  delete proto.get;

  const thrown = {};
  const throwsKey = {
    [Symbol.toPrimitive]() {
      throw thrown;
    }
  };
  try {
    proto.__lookupGetter__.call({}, throwsKey);
    out.push("accepted-key");
  } catch (error) {
    out.push(error === thrown);
  }
  const throwsTrap = new Proxy(
    {},
    {
      getOwnPropertyDescriptor() {
        throw thrown;
      }
    }
  );
  try {
    proto.__lookupSetter__.call(throwsTrap, "x");
    out.push("accepted-trap");
  } catch (error) {
    out.push(error === thrown);
  }

  const original = proto.__lookupGetter__;
  delete proto.__lookupGetter__;
  out.push(object.__lookupGetter__ === undefined);
  Object.defineProperty(proto, "__lookupGetter__", {
    value: original,
    writable: true,
    configurable: true
  });
  console.log(out.join("|"));
}
