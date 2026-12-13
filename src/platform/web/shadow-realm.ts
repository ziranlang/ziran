// Each compiled realm program runs in a separate Runtime. Only primitives
// and fresh, non-constructible callable wrappers can cross the boundary.
type Evaluate = (source: string) => unknown;

function wrap(value: unknown): unknown {
  if (typeof value !== "function") {
    if (value !== null && typeof value === "object") {
      throw new TypeError("only primitives and functions can cross realms");
    }
    return value;
  }
  const wrapped = {
    invoke(this: unknown, ...args: unknown[]) {
      const receiver = wrap(this);
      const params = args.map(wrap);
      let result: unknown;
      try {
        result = Reflect.apply(value as Function, receiver, params);
      } catch {
        throw new TypeError("ShadowRealm execution failed");
      }
      return wrap(result);
    }
  }.invoke;
  const length = value.length;
  const name = value.name;
  Object.defineProperties(wrapped, {
    name: { value: typeof name === "string" ? name : "", configurable: true },
    length: {
      value: typeof length === "number" && length > 0 ? Math.floor(length) : 0,
      configurable: true
    }
  });
  return wrapped;
}

export function shadowRealmIntrinsic() {
  const states = new WeakMap<object, Evaluate | undefined>();
  function check(instance: object) {
    if (!states.has(instance)) {
      throw new TypeError("incompatible ShadowRealm receiver");
    }
  }
  class ShadowRealm {
    constructor() {
      states.set(this, undefined);
    }
    evaluate(source: string) {
      check(this);
      if (typeof source !== "string") {
        throw new TypeError("ShadowRealm.evaluate requires a string");
      }
      const run = states.get(this);
      if (!run) {
        throw new EvalError("Script source was not known at compile time");
      }
      let result: unknown;
      try {
        result = run(source);
      } catch {
        throw new TypeError("ShadowRealm execution failed");
      }
      return wrap(result);
    }
    importValue(_specifier: string, _binding: string) {
      check(this);
      return Promise.reject(new TypeError("module is not linked in this ShadowRealm"));
    }
  }
  Object.defineProperty(ShadowRealm.prototype, Symbol.toStringTag, {
    configurable: true,
    value: "ShadowRealm"
  });
  return {
    constructor: ShadowRealm,
    link(instance: object, evaluate: Evaluate) {
      check(instance);
      if (states.get(instance)) {
        throw new TypeError("invalid ShadowRealm script table");
      }
      states.set(instance, evaluate);
      return instance;
    }
  };
}
