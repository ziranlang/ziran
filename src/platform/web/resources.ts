import { type PromiseClass, promiseState, type Settlement } from "./promise.ts";

// Well-known keys are shared across realms, outside the global symbol registry.
// Older Node hosts expose registered Node-specific disposal keys instead.
function wellKnown(key: "dispose" | "asyncDispose") {
  const symbol = Symbol[key];
  return typeof symbol === "symbol" && Symbol.keyFor(symbol) === undefined
    ? symbol
    : Symbol(`Symbol.${key}`);
}

export const disposeKey = wellKnown("dispose");
export const asyncDisposeKey = wellKnown("asyncDispose");

type Resource = "DisposableStack" | "AsyncDisposableStack" | "SuppressedError";
type Constructors = Record<Resource, any>;
const realms = new WeakMap<Function, Constructors>();
type Entry = () => unknown;
type Stack = { entries: Entry[]; disposed: boolean; async: boolean };
const stacks = new WeakMap<object, Stack>();

function field(value: unknown) {
  return { value, writable: true, configurable: true };
}

// A foreign newTarget with a primitive prototype selects its own realm's
// intrinsic. Read the prototype once, including for a proxied newTarget.
function prototypeOf(target: Function, name: Resource, home: Constructors) {
  const proto = target.prototype;
  if (Object(proto) === proto) {
    return proto;
  }
  const realm = realms.get(Object.getPrototypeOf(target)) ?? home;
  return realm[name].prototype;
}

export function resourceIntrinsics(
  objectPrototype: object,
  functionPrototype: Function,
  ErrorCtor: ErrorConstructor,
  errorPrototype: object,
  ZxPromise: PromiseClass,
  checkTrap: () => void
) {
  const home = {} as Constructors;
  realms.set(functionPrototype, home);
  const suppressedPrototype = Object.create(errorPrototype, {
    name: field("SuppressedError"),
    message: field("")
  });
  const makeError = (args: any[], target: Function) => {
    const proto = prototypeOf(target, "SuppressedError", home);
    const error = Object.setPrototypeOf(new ErrorCtor(args[2]), proto);
    return Object.defineProperties(error, {
      error: field(args[0]),
      suppressed: field(args[1])
    });
  };
  const SuppressedError = new Proxy(
    function SuppressedError(_error, _suppressed, _message) {},
    {
      apply(_target, _this, args) {
        return makeError(args, SuppressedError);
      },
      construct(_target, args, newTarget) {
        return makeError(args, newTarget);
      }
    }
  );
  home.SuppressedError = SuppressedError;
  Object.setPrototypeOf(SuppressedError, ErrorCtor);
  Object.defineProperties(SuppressedError, {
    name: { value: "SuppressedError", configurable: true },
    prototype: { value: suppressedPrototype, writable: false }
  });
  Object.defineProperty(suppressedPrototype, "constructor", field(SuppressedError));
  function failure(prior: Settlement, value: unknown): Settlement {
    return {
      ok: false,
      value: prior.ok
        ? value
        : new home.SuppressedError(
            value,
            prior.value,
            "An error was suppressed during disposal"
          )
    };
  }

  function createStack(async: boolean) {
    const name = async ? "AsyncDisposableStack" : "DisposableStack";
    const proto = Object.create(objectPrototype);
    const ctor = new Proxy(
      function () {
        throw new TypeError(`${name} requires new`);
      },
      {
        construct(_target, _args, newTarget) {
          const instance = Object.create(prototypeOf(newTarget, name, home));
          stacks.set(instance, { entries: [], disposed: false, async });
          return instance;
        }
      }
    );
    Object.setPrototypeOf(ctor, functionPrototype);
    Object.defineProperties(ctor, {
      name: { value: name, configurable: true },
      prototype: { value: proto, writable: false }
    });
    function state(value: object, pending = false) {
      const stack = stacks.get(value);
      if (!stack || stack.async !== async) {
        throw new TypeError(`Expected a ${name}`);
      }
      if (pending && stack.disposed) {
        throw new ReferenceError("disposable stack is already disposed");
      }
      return stack;
    }
    function take(stack: Stack) {
      stack.disposed = true;
      const entries = stack.entries;
      stack.entries = [];
      return entries;
    }
    const methods = {
      get disposed() {
        return state(this).disposed;
      },
      use(value: any) {
        const stack = state(this, true);
        if (value == null) {
          return value;
        }
        if (Object(value) !== value) {
          throw new TypeError("expected a disposable resource");
        }
        const asyncMethod = async ? value[asyncDisposeKey] : undefined;
        const method = asyncMethod ?? value[disposeKey];
        if (typeof method !== "function") {
          throw new TypeError("expected a disposable resource");
        }
        stack.entries.push(() => {
          const result = Reflect.apply(method, value, []);
          return asyncMethod == null ? undefined : result;
        });
        return value;
      },
      adopt(value: unknown, callback: Function) {
        const stack = state(this, true);
        if (typeof callback !== "function") {
          throw new TypeError("expected a disposal callback");
        }
        stack.entries.push(() => callback(value));
        return value;
      },
      defer(callback: Entry) {
        const stack = state(this, true);
        if (typeof callback !== "function") {
          throw new TypeError("expected a disposal callback");
        }
        stack.entries.push(callback);
      },
      move() {
        const stack = state(this, true);
        const target = Reflect.construct(ctor, []);
        state(target).entries = take(stack);
        return target;
      }
    };
    const cleanup = {
      dispose() {
        const entries = take(state(this));
        let result: Settlement = { ok: true, value: undefined };
        while (entries.length) {
          try {
            entries.pop()!();
          } catch (error) {
            checkTrap();
            result = failure(result, error);
          }
        }
        if (!result.ok) {
          throw result.value;
        }
      },
      disposeAsync() {
        const completion = new ZxPromise();
        let entries: Entry[];
        try {
          entries = take(state(this));
        } catch (value) {
          promiseState(completion).settle({ ok: false, value });
          return completion;
        }
        let result: Settlement = { ok: true, value: undefined };
        // Consume each settlement before invoking the next callback. A thrown
        // exception does not prevent earlier resources from being released.
        const next = () => {
          while (entries.length) {
            const current = new ZxPromise();
            try {
              promiseState(current).settle({ ok: true, value: entries.pop()!() });
            } catch (error) {
              checkTrap();
              result = failure(result, error);
              continue;
            }
            current.then(next, (error: unknown) => {
              result = failure(result, error);
              next();
            });
            return;
          }
          promiseState(completion).settle(result);
        };
        next();
        return completion;
      }
    };
    const key = async ? "disposeAsync" : "dispose";
    const descriptors = Object.getOwnPropertyDescriptors(methods);
    for (const descriptor of Object.values(descriptors)) {
      descriptor.enumerable = false;
    }
    Object.defineProperties(proto, {
      ...descriptors,
      constructor: field(ctor),
      [key]: field(cleanup[key]),
      [async ? asyncDisposeKey : disposeKey]: field(cleanup[key]),
      [Symbol.toStringTag]: { value: name, configurable: true }
    });
    return ctor;
  }
  home.DisposableStack = createStack(false);
  home.AsyncDisposableStack = createStack(true);
  return home;
}

export function installRealmResources(
  realm: any,
  ZxPromise: PromiseClass,
  checkTrap: () => void
) {
  const intrinsics = resourceIntrinsics(
    realm.Object.prototype,
    realm.Function.prototype,
    realm.Error,
    realm.Error.prototype,
    ZxPromise,
    checkTrap
  );
  for (const name of Object.keys(intrinsics)) {
    Object.defineProperty(realm, name, field(intrinsics[name]));
  }
  for (const [key, symbol] of [
    ["dispose", disposeKey],
    ["asyncDispose", asyncDisposeKey]
  ] as const) {
    if (!Object.hasOwn(realm.Symbol, key)) {
      Object.defineProperty(realm.Symbol, key, { value: symbol });
    }
  }
  return realm;
}
