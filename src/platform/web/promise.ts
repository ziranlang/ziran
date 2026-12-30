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
export type PromiseClass = ReturnType<typeof promiseIntrinsics>["ZxPromise"];
export type ZxPromise = InstanceType<PromiseClass>;

// Internal records live outside the guest object's property namespace. A user
// can define result, observe or settle on an instance without changing its jobs.
const records = new WeakMap<object, PromiseState>();

export function isZxPromise(value: unknown): value is ZxPromise {
  return records.has(value as object);
}

export function promiseState(
  promise: ZxPromise,
  TypeErrorCtor: TypeErrorConstructor = TypeError
) {
  const state = records.get(promise);
  if (!state) {
    throw new TypeErrorCtor("expected a Promise receiver");
  }
  return state;
}

class PromiseState {
  result?: Settlement;
  #observers?: Listener | Listener[];
  readonly #owner: ZxPromise;
  readonly #TypeError: TypeErrorConstructor;
  readonly #checkTrap: () => void;

  constructor(
    owner: ZxPromise,
    TypeErrorCtor: TypeErrorConstructor,
    checkTrap: () => void
  ) {
    this.#TypeError = TypeErrorCtor;
    this.#checkTrap = checkTrap;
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
      this.#checkTrap();
      complete(false, error);
    }
  }

  observe(observer: Listener) {
    if (this.result) {
      observer(this.result);
    } else if (!this.#observers) {
      this.#observers = observer;
    } else if (Array.isArray(this.#observers)) {
      this.#observers.push(observer);
    } else {
      this.#observers = [this.#observers, observer];
    }
  }

  settle(result: Settlement) {
    if (this.result) {
      return;
    }
    if (result.ok && result.value === this.#owner) {
      result = {
        ok: false,
        value: new this.#TypeError("a promise cannot settle to itself")
      };
    }
    const value = result.value;
    if (
      result.ok &&
      value != null &&
      (typeof value === "object" || typeof value === "function")
    ) {
      try {
        const then = (value as any).then;
        // Adoption invokes even an intrinsic then in a job. Its species
        // lookup and relative order with other reactions are observable.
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
        this.#checkTrap();
        result = { ok: false, value: error };
      }
    }
    this.settleExactly(result);
  }

  // Settles with the value itself, also when that has a "then".
  settleExactly(result: Settlement) {
    if (this.result) {
      return false;
    }
    this.result = result;
    const observers = this.#observers;
    this.#observers = undefined;
    if (Array.isArray(observers)) {
      for (const observer of observers) {
        observer(result);
      }
    } else {
      observers?.(result);
    }
    return true;
  }
}

// Check IsConstructor without invoking the species or reading its prototype.
const constructorCheck = new Proxy(function () {}, { construct: () => ({}) });

// A foreign constructor with a primitive prototype selects its own realm's
// intrinsic Promise prototype and needs a native promise with that brand.
const realmPromises = new WeakMap<Function, PromiseConstructor>();

export function registerPromiseRealm(realm: any) {
  realmPromises.set(realm.Function.prototype, realm.Promise);
  return realm;
}

export function promiseIntrinsics(
  arrayPrototype: object,
  objectPrototype: object,
  TypeErrorCtor: TypeErrorConstructor,
  // Throws again after a trap, so no rejection hides one from its program.
  checkTrap: () => void
) {
  // Reject invalid constructors in the guest realm without catching exceptions
  // thrown by the supplied constructor or its prototype getter.
  function requireConstructor(ctor: Function) {
    if (ctor !== promiseConstructor) {
      try {
        Reflect.construct(constructorCheck, [], ctor);
      } catch {
        throw new TypeErrorCtor("invalid promise constructor");
      }
    }
  }

  function speciesConstructor(promise: object) {
    if (Object(promise) !== promise) {
      throw new TypeErrorCtor("invalid promise receiver");
    }
    const ctor = promise.constructor;
    if (ctor === undefined) {
      return promiseConstructor;
    }
    if (Object(ctor) !== ctor) {
      throw new TypeErrorCtor("invalid promise constructor");
    }
    const species = ctor[Symbol.species];
    if (species == null) {
      return promiseConstructor;
    }
    requireConstructor(species);
    return species;
  }

  // Promise combinators are generic. Keep the VM's suspension records on the
  // constructed object, including when a class supplies its own constructor.
  function promiseCapability(ctor: Function) {
    requireConstructor(ctor);
    let resolve: Function, reject: Function;
    const promise = Reflect.construct(ctor, [
      (ok, fail) => {
        if (resolve !== undefined || reject !== undefined) {
          throw new TypeErrorCtor("promise executor called twice");
        }
        resolve = ok;
        reject = fail;
      }
    ]);
    if (typeof resolve !== "function" || typeof reject !== "function") {
      throw new TypeErrorCtor("promise constructor did not provide resolvers");
    }
    return { promise, resolve, reject };
  }

  function promiseResolve(ctor: Function, value: unknown) {
    if (Object(ctor) !== ctor) {
      throw new TypeErrorCtor("invalid promise constructor");
    }
    if (isZxPromise(value) && value.constructor === ctor) {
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
        throw new TypeErrorCtor("resolve is not callable");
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
      checkTrap();
      reject(error);
    }
    return promise;
  }

  // Keep the result list private until resolution. The resolver must read
  // `then` on the guest Array prototype, even for an empty iterable.
  function collect(ctor: typeof ZxPromise, input: Iterable<unknown>, settled: boolean) {
    const { promise, resolve, reject } = promiseCapability(ctor);
    try {
      const lookup = ctor.resolve;
      if (typeof lookup !== "function") {
        throw new TypeErrorCtor("resolve is not callable");
      }
      const values: unknown[] = [];
      let remaining = 1;
      const finish = () => {
        if (!--remaining) {
          return resolve(Object.setPrototypeOf(values, arrayPrototype));
        }
      };
      for (const value of input) {
        const index = values.length;
        values.push(undefined);
        const item = Reflect.apply(lookup, ctor, [value]);
        remaining++;
        let called = false;
        const done = (result: unknown) => {
          if (!called) {
            called = true;
            values[index] = result;
            return finish();
          }
        };
        item.then(
          settled
            ? (value) =>
                done({ __proto__: objectPrototype, status: "fulfilled", value })
            : done,
          settled
            ? (reason) =>
                done({ __proto__: objectPrototype, status: "rejected", reason })
            : reject
        );
      }
      finish();
    } catch (error) {
      checkTrap();
      reject(error);
    }
    return promise;
  }

  class ZxPromise {
    constructor(executor?: Function) {
      const state = new PromiseState(this, TypeErrorCtor, checkTrap);
      records.set(this, state);
      if (!arguments.length) {
        return;
      }
      if (typeof executor !== "function") {
        throw new TypeErrorCtor("Promise needs an executor");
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
          checkTrap();
          return ZxPromise.reject.call(ctor, error);
        }
      }
      const { promise, resolve, reject } = promiseCapability(ctor);
      try {
        resolve(callback(...args));
      } catch (error) {
        checkTrap();
        reject(error);
      }
      return promise;
    }
    static all(input) {
      return collect(this, input, false);
    }
    static allSettled(input) {
      return collect(this, input, true);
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
      const state = promiseState(this, TypeErrorCtor);
      const { promise, resolve, reject } = promiseCapability(speciesConstructor(this));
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
              checkTrap();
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
      const ctor = speciesConstructor(this);
      if (typeof cleanup !== "function") {
        return this.then(cleanup, cleanup);
      }
      // PromiseResolve must recognize promises created by the guest constructor.
      // It uses the returned promise directly without consulting ctor.resolve.
      return this.then(
        (value) => promiseResolve(ctor, cleanup()).then(() => value),
        (reason) =>
          promiseResolve(ctor, cleanup()).then(() => {
            throw reason;
          })
      );
    }
  }

  // Reject ordinary calls before the executor runs. Construction validates the
  // executor before looking up the result's prototype, exactly once.
  const promiseConstructor = new Proxy(ZxPromise, {
    apply() {
      throw new TypeErrorCtor("Promise requires new");
    },
    construct(target, args, newTarget) {
      const executor = args[0];
      if (typeof executor !== "function") {
        throw new TypeErrorCtor("Promise needs an executor");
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

  Object.setPrototypeOf(ZxPromise.prototype, objectPrototype);
  return { ZxPromise, promiseConstructor };
}

// Web IDL converts a non-native promise to a different object by reading
// `then`. Supply a host promise backed by the guest's internal settlement
// record and recover the guest object when the event is read back.
const rejectionEvent = globalThis.PromiseRejectionEvent;
const eventPromises = new WeakMap<object, ZxPromise>();

export function eventArguments(
  target: Function,
  items: unknown[],
  settle: (value: unknown) => Promise<unknown>
) {
  if (!rejectionEvent || target !== rejectionEvent) {
    return items;
  }
  const init = items[1];
  if (init === null || (typeof init !== "object" && typeof init !== "function")) {
    return items;
  }
  // Let Web IDL request fields in its normal order. A separate proxy target
  // also works for frozen dictionaries and preserves the getter receiver.
  const dictionary = new Proxy(
    {},
    {
      get(_, key) {
        const value = (init as Record<PropertyKey, unknown>)[key];
        if (key !== "promise" || !isZxPromise(value)) {
          return value;
        }
        const host = settle(value);
        // Only the guest owns rejection reporting. The bridge is internal.
        void host.catch(() => {});
        eventPromises.set(host, value);
        return host;
      }
    }
  );
  return [items[0], dictionary];
}

export function eventPromise(value: unknown) {
  return eventPromises.get(value as object) ?? value;
}

// A page can return the same promise more than once, as when two callers
// wait for one custom element definition. Keep one awaitable in this realm.
export function hostPromises(ZxPromise: PromiseClass) {
  const known = new WeakMap<object, ZxPromise>();
  return (value: unknown) => {
    // Looking further up the chain could run the traps of a program's proxy.
    if (
      typeof value !== "object" ||
      value === null ||
      Object.getPrototypeOf(value) !== Promise.prototype
    ) {
      return value;
    }
    const prior = known.get(value);
    if (prior) {
      return prior;
    }
    const guest = new ZxPromise();
    const state = promiseState(guest);
    try {
      // Use the intrinsic brand check and forward the already settled value.
      // Reading `then` here would observe an override or assimilate a thenable twice.
      Promise.prototype.then.call(
        value,
        (item: unknown) => {
          state.settleExactly({ ok: true, value: item });
        },
        (error: unknown) => {
          state.settleExactly({ ok: false, value: error });
        }
      );
    } catch (error) {
      // Object.create(Promise.prototype) has no internal promise record.
      if (error instanceof TypeError) {
        return value;
      }
      throw error;
    }
    known.set(value, guest);
    return guest;
  };
}
