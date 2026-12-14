// Jobs inherit the bindings at registration. Never mutate a captured map.
export let asyncContext: Map<object, unknown> | undefined;

export function swapAsyncContext(next: typeof asyncContext) {
  const previous = asyncContext;
  asyncContext = next;
  return previous;
}

export function inContext(
  context: typeof asyncContext,
  callback: Function,
  args: unknown[],
  receiver?: unknown
) {
  const previous = swapAsyncContext(context);
  try {
    return Reflect.apply(callback, receiver, args);
  } finally {
    asyncContext = previous;
  }
}

export type Settlement = { ok: boolean; value: unknown };

export type Listener = (result: Settlement) => void;
type Observer = Listener | PromiseState;

// Promise combinators are generic. Keep the VM's suspension records on the
// constructed object, including when a class supplies its own constructor.
function promiseCapability(ctor: Function) {
  let resolve: Function, reject: Function;
  const promise = Reflect.construct(ctor, [
    (ok, fail) => {
      if (resolve !== undefined || reject !== undefined) {
        throw new TypeError("promise executor called twice");
      }
      resolve = ok;
      reject = fail;
    }
  ]);
  if (typeof resolve !== "function" || typeof reject !== "function") {
    throw new TypeError("promise constructor did not provide resolvers");
  }
  return { promise, resolve, reject };
}

function promiseResolve(ctor: Function, value: unknown) {
  if (Object(ctor) !== ctor) {
    throw new TypeError("invalid promise constructor");
  }
  if (records.has(value as object) && (value as ZxPromise).constructor === ctor) {
    return value;
  }
  const { promise, resolve } = promiseCapability(ctor);
  resolve(value);
  return promise;
}

function keyedPromises(ctor: any, input: object, settled: boolean) {
  const { promise, resolve, reject } = promiseCapability(ctor);
  try {
    const lookup = ctor.resolve;
    if (typeof lookup !== "function") {
      throw new TypeError("resolve is not callable");
    }
    const values = Object.create(null);
    let remaining = 1;
    for (const key of Reflect.ownKeys(input)) {
      if (!Object.prototype.propertyIsEnumerable.call(input, key)) {
        continue;
      }
      const item = Reflect.apply(lookup, ctor, [input[key]]) as any;
      values[key] = undefined;
      remaining++;
      let called = false;
      const done = (value) => {
        if (called) {
          return;
        }
        called = true;
        values[key] = value;
        if (!--remaining) {
          resolve(values);
        }
      };
      item.then(
        settled ? (value) => done({ status: "fulfilled", value }) : done,
        settled ? (reason) => done({ status: "rejected", reason }) : reject
      );
    }
    if (!--remaining) {
      resolve(values);
    }
  } catch (error) {
    reject(error);
  }
  return promise;
}

// Internal records live outside the guest object's property namespace. A user
// can define result, observe or settle on an instance without changing its jobs.
const records = new WeakMap<object, PromiseState>();

export function promiseState(promise: ZxPromise) {
  const state = records.get(promise);
  if (!state) {
    throw new TypeError("expected a Promise receiver");
  }
  return state;
}

class PromiseState {
  result?: Settlement;
  #observers?: Observer | Observer[];
  readonly #owner: ZxPromise;
  constructor(owner: ZxPromise) {
    this.#owner = owner;
  }

  runExecutor(executor: Function) {
    // Spend both resolvers on the first call, even during adoption.
    let called = false;
    const complete = (ok: boolean, value: unknown) => {
      if (called) {
        return;
      }
      called = true;
      this.settle({ ok, value });
    };
    try {
      executor(
        (value) => complete(true, value),
        (reason) => complete(false, reason)
      );
    } catch (error) {
      complete(false, error);
    }
  }

  observe(observer: Observer) {
    if (this.result) {
      if (typeof observer === "function") {
        observer(this.result);
      } else {
        observer.settle(this.result);
      }
    } else if (!this.#observers) {
      this.#observers = observer;
    } else if (Array.isArray(this.#observers)) {
      this.#observers.push(observer);
    } else {
      this.#observers = [this.#observers, observer];
    }
  }

  settle(result: Settlement) {
    if (result.ok && result.value === this.#owner) {
      result = { ok: false, value: new TypeError("a promise cannot settle to itself") };
    }
    if (this.result) {
      return;
    }
    const value = result.value;
    if (
      result.ok &&
      value != null &&
      (typeof value === "object" || typeof value === "function")
    ) {
      try {
        const then = (value as any).then;
        if (records.has(value) && then === ZxPromise.prototype.then) {
          promiseState(value as ZxPromise).observe(this);
          return;
        }
        if (typeof then === "function") {
          const context = asyncContext;
          queueMicrotask(() =>
            this.runExecutor((resolve, reject) =>
              inContext(context, then, [resolve, reject], value)
            )
          );
          return;
        }
      } catch (error) {
        result = { ok: false, value: error };
      }
    }
    // An async function can return another promise. Forward its result in
    // registration order without recursing or allocating for a single observer.
    let next: Observer = this;
    let remaining: Observer[] | undefined;
    while (next) {
      if (typeof next === "function") {
        next(result);
      } else {
        next.result = result;
        const observers = next.#observers;
        next.#observers = undefined;
        if (Array.isArray(observers)) {
          remaining ??= [];
          for (let i = observers.length - 1; i >= 0; i--) {
            remaining.push(observers[i]);
          }
        } else if (observers) {
          next = observers;
          continue;
        }
      }
      next = remaining?.pop();
    }
  }
}

export class ZxPromise {
  constructor(executor?: Function) {
    const state = new PromiseState(this);
    records.set(this, state);
    if (!arguments.length) {
      return;
    }
    if (typeof executor !== "function") {
      throw new TypeError("Promise needs an executor");
    }
    state.runExecutor(executor);
  }

  static get [Symbol.species]() {
    return this;
  }

  static withResolvers() {
    return promiseCapability(this);
  }
  static resolve(value?: unknown) {
    return promiseResolve(this, value);
  }
  static reject(reason?: unknown) {
    const { promise, reject } = promiseCapability(this);
    reject(reason);
    return promise;
  }
  static try(callback: Function, ...args: unknown[]) {
    const ctor = this;
    if (ctor === promiseConstructor) {
      try {
        return promiseResolve(ctor, callback(...args));
      } catch (error) {
        return ZxPromise.reject.call(ctor, error);
      }
    }
    const { promise, resolve, reject } = promiseCapability(ctor);
    try {
      resolve(callback(...args));
    } catch (error) {
      reject(error);
    }
    return promise;
  }
  static all(input) {
    return Reflect.apply(Promise.all, this, [input]);
  }
  static allSettled(input) {
    return Reflect.apply(Promise.allSettled, this, [input]);
  }
  static any(input) {
    return Reflect.apply(Promise.any, this, [input]);
  }
  static race(input) {
    return Reflect.apply(Promise.race, this, [input]);
  }
  static allKeyed(input) {
    return keyedPromises(this, input, false);
  }
  static allSettledKeyed(input) {
    return keyedPromises(this, input, true);
  }

  then(fulfilled?: Function, rejected?: Function) {
    const state = promiseState(this);
    const ctor = this.constructor;
    if (
      ctor !== undefined &&
      (ctor === null || (typeof ctor !== "object" && typeof ctor !== "function"))
    ) {
      throw new TypeError("invalid promise constructor");
    }
    const { promise, resolve, reject } = promiseCapability(
      ctor?.[Symbol.species] ?? promiseConstructor
    );
    const context = asyncContext;
    state.observe((result) =>
      queueMicrotask(() => {
        const previous = swapAsyncContext(context);
        try {
          const callback = result.ok ? fulfilled : rejected;
          if (typeof callback !== "function") {
            (result.ok ? resolve : reject)(result.value);
            return;
          }
          try {
            resolve(callback(result.value));
          } catch (error) {
            reject(error);
          }
        } finally {
          asyncContext = previous;
        }
      })
    );
    return promise;
  }

  catch(rejected?: Function) {
    return this.then(undefined, rejected);
  }

  finally(cleanup?: Function) {
    return Reflect.apply(Promise.prototype.finally, this, [cleanup]);
  }
}

// A foreign constructor with a primitive prototype selects its own realm's
// intrinsic Promise prototype and needs a native promise with that brand.
const realmPromises = new WeakMap<Function, PromiseConstructor>();

export function registerPromiseRealm(realm: any) {
  realmPromises.set(realm.Function.prototype, realm.Promise);
  return realm;
}

// A class rejects ordinary calls before the executor runs. The construct trap
// validates the executor before looking up the result's prototype, exactly once.
export const promiseConstructor = new Proxy(ZxPromise, {
  construct(target, args, newTarget) {
    const executor = args[0];
    if (typeof executor !== "function") {
      throw new TypeError("Promise needs an executor");
    }
    const prototype = newTarget.prototype;
    if (Object(prototype) !== prototype) {
      const foreign = realmPromises.get(Object.getPrototypeOf(newTarget));
      if (foreign) {
        return new foreign(executor);
      }
    }
    const result = new target();
    if (Object(prototype) === prototype && prototype !== target.prototype) {
      Object.setPrototypeOf(result, prototype);
    }
    promiseState(result).runExecutor(executor);
    return result;
  }
});
Object.defineProperty(ZxPromise, "name", { value: "Promise", configurable: true });
Object.defineProperty(ZxPromise.prototype, Symbol.toStringTag, {
  value: "Promise",
  configurable: true
});
Object.defineProperty(ZxPromise.prototype, "constructor", {
  value: promiseConstructor,
  writable: true,
  configurable: true
});

// Browser APIs such as fetch() and Response.text() produce native promises.
export function fromHost(value: unknown) {
  if (!(value instanceof Promise)) {
    return value;
  }
  return new ZxPromise((resolve, reject) => value.then(resolve, reject));
}
