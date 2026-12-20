import { probe as sumProbe } from "./js-math.mjs";
import { same, kind, className, call } from "./value-calls.c";
import { print } from "ziran";

// This module initializes after its JavaScript dependency. Installation must
// preserve function identity and later program replacements across modules.
const namespace: Math = Math;
const alias = namespace.sumPrecise;

export function probe(): number {
  const scalar: number = namespace.abs(-43);
  const binary: number = namespace.pow(43, 1);
  const variadic: number = namespace.max(1, 43, 2);
  const custom = {
    [Symbol.iterator]() {
      let done = false;
      return {
        next(): { value: number; done: false } | { value: undefined; done: true } {
          if (done) {
            return { value: undefined, done: true };
          }
          done = true;
          return { value: 43, done: false };
        }
      };
    }
  };
  const declared: Iterable<number> = custom;
  if (
    scalar !== 43 ||
    binary !== 43 ||
    variadic !== 43 ||
    namespace.sumPrecise(custom) !== 43 ||
    namespace.sumPrecise(declared) !== 43
  ) {
    throw new Error("typed Math methods");
  }
  if (sumProbe() !== 43 || alias !== namespace.sumPrecise) {
    throw new Error("alias");
  }
  if (!same(null, null) || !same(undefined, undefined) || same(null, undefined)) {
    throw new Error("absent/null");
  }
  if (same(NaN, NaN) || !same(-0, 0) || same(true, 1)) {
    throw new Error("scalar equality");
  }
  const object = {};
  if (!same(object, object) || same(object, {}) || !same("café😀", "café" + "😀")) {
    throw new Error("identity/code units");
  }
  const symbol = Symbol();
  if (
    kind(undefined) !== 0 ||
    kind(1) !== 1 ||
    kind(false) !== 2 ||
    kind("") !== 3 ||
    kind([]) !== 4 ||
    kind(object) !== 5 ||
    kind(probe) !== 6 ||
    kind(null) !== 7 ||
    kind(symbol) !== 9 ||
    kind(1n) !== 9 ||
    className(symbol) !== "Symbol" ||
    className(1n) !== "BigInt" ||
    className(1) !== undefined
  ) {
    throw new Error("storage category");
  }
  if (globalThis.Math !== namespace || globalThis["Math"].sumPrecise([1, 42]) !== 43) {
    throw new Error("headless Math");
  }
  const shadow = (globalThis: { Math: number }) => globalThis.Math;
  if (shadow({ Math: 43 }) !== 43) {
    throw new Error("global shadow");
  }
  const array = [1, 42];
  const iterator = call(array[Symbol.iterator], array, []);
  if (
    call(iterator.next, iterator, []).value !== 1 ||
    call(iterator.next, iterator, []).value !== 42 ||
    !call(iterator.next, iterator, []).done
  ) {
    throw new Error("native receiver");
  }
  const functionValue = function (this: any, value: number) {
    return this.answer + value;
  };
  if (call(functionValue, { answer: 40 }, [3]) !== 43) {
    throw new Error("guest receiver");
  }
  const bound = functionValue.bind({ answer: 40 });
  if (call(bound, { answer: 0 }, [3]) !== 43) {
    throw new Error("bound receiver");
  }
  const partial = functionValue.bind({ answer: 40 }, 3);
  const proxy = new Proxy(functionValue, {
    apply(target, receiver, argumentsList) {
      return Reflect.apply(target, receiver, argumentsList);
    }
  });
  if (
    call(partial, { answer: 0 }, []) !== 43 ||
    call(proxy, { answer: 40 }, [3]) !== 43 ||
    call(namespace.abs, { ignored: true }, [-43]) !== 43
  ) {
    throw new Error("receiver wrapper parity");
  }
  return 43;
}

export function main() {
  print(probe());
}
