import { createSumPrecise } from "../../modules/javascript/math.c";
import { nearLimit } from "./js-math-limit.c";
import { print } from "ziran";

function check(condition, message) {
  if (!condition) {
    throw new Error(message);
  }
}

export function probe() {
  const absolute = Math.abs;
  check(absolute.call({ ignored: true }, -43) === 43, "Math receiver ignored");
  check(globalThis.Math === Math, "headless namespace identity");
  check(
    Math.abs(null) === 0 &&
      Math.abs(false) === 0 &&
      Math.abs(true) === 1 &&
      Number.isNaN(Math.abs()) &&
      Number.isNaN(Math.abs(undefined)) &&
      Number.isNaN(Math.pow(1)) &&
      Math.pow(NaN, 0) === 1 &&
      Number.isNaN(Math.pow(1, Infinity)),
    "primitive conversion and missing arguments"
  );
  const ignored = {
    valueOf() {
      throw new Error("extra argument conversion");
    }
  };
  check(Math.abs(-43, ignored) === 43, "extra unary arguments ignored");
  check(
    Math.abs([]) === 0 &&
      Math.abs([-43]) === 43 &&
      Math.abs(new Number(-43)) === 43 &&
      Math.abs(new Boolean(true)) === 1 &&
      Number.isNaN(Math.abs({})),
    "inherited conversion methods"
  );
  check(Object.prototype.toString.call(Math) === "[object Math]", "Math tag");
  const constant = Object.getOwnPropertyDescriptor(Math, "PI");
  const method = Object.getOwnPropertyDescriptor(Math, "abs");
  check(
    constant.value === Math.PI &&
      !constant.writable &&
      !constant.enumerable &&
      !constant.configurable &&
      method.value === absolute &&
      method.writable &&
      !method.enumerable &&
      method.configurable &&
      absolute.name === "abs" &&
      absolute.length === 1 &&
      Math.pow.length === 2 &&
      Math.min.length === 2 &&
      Math.hypot.length === 2 &&
      Math.random.length === 0,
    "Math descriptors and method metadata"
  );
  check(Math.round(0.5) === 1 && Object.is(Math.round(-0.5), -0), "round ties");
  check(Object.is(Math.sign(-0), -0) && Number.isNaN(Math.sign(NaN)), "sign");
  check(
    Math.min() === Infinity && Math.max() === -Infinity && Math.hypot() === 0,
    "empty variadics"
  );
  check(
    Object.is(Math.min(0, -0), -0) && Object.is(Math.max(-0, 0), 0),
    "variadic zero signs"
  );
  check(Math.hypot(NaN, Infinity) === Infinity, "hypot infinity priority");
  check(
    Math.clz32(-1) === 0 && Math.clz32() === 32 && Math.imul(0xffffffff, 5) === -5,
    "integer coercion"
  );
  check(
    Math.fround(16777217) === 16777216 && Math.f16round(2049) === 2048,
    "binary rounding"
  );
  for (const [text, expected] of [
    ["", 0],
    ["\u00a0\u2028-12.5e1\ufeff", 125],
    ["+.5", 0.5],
    ["0x20000000000001", 9007199254740992],
    ["0o53", 43],
    ["0b101011", 43],
    ["4.9406564584124654e-324", 5e-324],
    ["1e309", Infinity],
    ["9007199254740993", 9007199254740992]
  ]) {
    check(Math.abs(text) === expected, "numeric text " + text);
  }
  for (const text of ["-0x1", "0b2", "0x", "1_0", "inf", "1e", "1\u00002"]) {
    check(Number.isNaN(Math.abs(text)), "invalid numeric text " + text);
  }
  let order = "";
  const convertible = {
    [Symbol.toPrimitive](hint) {
      check(this === convertible && hint === "number", "conversion receiver/hint");
      order += "p";
      return "-43";
    },
    valueOf() {
      throw new Error("exotic conversion must win");
    }
  };
  check(Math.abs(convertible) === 43 && order === "p", "exotic conversion");
  const ordinary = {
    valueOf() {
      order += "v";
      return {};
    },
    toString() {
      order += "s";
      return "-43";
    }
  };
  check(Math.abs(ordinary) === 43 && order === "pvs", "ordinary conversion order");
  const later = {
    valueOf() {
      order += "l";
      return 2;
    }
  };
  check(Number.isNaN(Math.min(NaN, later)) && order === "pvsl", "conversion after NaN");
  for (const invalid of [
    Symbol(),
    1n,
    { [Symbol.toPrimitive]: 1 },
    {
      valueOf() {
        return {};
      },
      toString() {
        return {};
      }
    }
  ]) {
    let failed = false;
    try {
      Math.abs(invalid);
    } catch (error) {
      failed = error instanceof TypeError;
    }
    check(failed, "numeric conversion error");
  }
  const sample = Math.random;
  check(sample.name === "random" && sample.length === 0, "random metadata");
  for (let i = 0; i < 16; i++) {
    const random = sample.call(ignored, ignored, Symbol("unused"));
    check(random >= 0 && random < 1, "random unit range");
  }
  const sum = Math.sumPrecise;
  check(sum.name === "sumPrecise" && sum.length === 1, "function metadata");
  check(sum === Math.sumPrecise, "namespace alias");
  check(createSumPrecise(Symbol.iterator)([1, 42]) === 43, "explicit factory");
  check(sum([1e100, 1, -1e100]) === 1, "cancellation");
  check(Object.is(sum([]), -0), "empty negative zero");
  check(Object.is(sum([-0, -0]), -0), "negative zero");
  check(Object.is(sum([-0, 0]), 0), "positive zero");
  check(sum([Infinity, 1]) === Infinity, "infinity");
  check(Number.isNaN(sum([Infinity, -Infinity])), "opposite infinities");
  check(Number.isNaN(sum([NaN, 1])), "nan");
  let reads = 0,
    closed = 0,
    calls = 0;
  const iterator = {
    [Symbol.iterator]() {
      check(this === iterator, "open receiver");
      return this;
    },
    get next() {
      reads++;
      return function () {
        check(this === iterator, "next receiver");
        calls++;
        return calls === 1 ? { value: 43, done: false } : { done: true };
      };
    },
    return() {
      closed++;
      return {};
    }
  };
  check(
    sum(iterator) === 43 && reads === 1 && calls === 2 && closed === 0,
    "cached next"
  );
  const original = {};
  for (const stage of ["next", "done", "value", "invalid"]) {
    closed = 0;
    const value = {
      [Symbol.iterator]() {
        return this;
      },
      next() {
        if (stage === "next") {
          throw original;
        }
        return {
          get done() {
            if (stage === "done") {
              throw original;
            }
            return false;
          },
          get value() {
            if (stage === "value") {
              throw original;
            }
            return "invalid";
          }
        };
      },
      return() {
        closed++;
        throw original;
      }
    };
    let error;
    try {
      sum(value);
    } catch (caught) {
      error = caught;
    }
    check(
      stage === "invalid" ? error instanceof TypeError : error === original,
      "throw precedence"
    );
    check(closed === (stage === "invalid" ? 1 : 0), "close timing");
  }
  for (const input of [undefined, null, 1, true, {}, "1", [1n], [Symbol()]]) {
    let rejected = false;
    try {
      sum(input);
    } catch (error) {
      rejected = error instanceof TypeError;
    }
    check(rejected, "invalid input");
  }
  closed = 0;
  let overflow;
  try {
    nearLimit({
      next() {
        return { value: "invalid", done: false };
      },
      return() {
        closed++;
        throw original;
      }
    });
  } catch (error) {
    overflow = error;
  }
  check(overflow instanceof RangeError && closed === 1, "count close precedence");
  const next = new Proxy(
    function () {
      return { done: true };
    },
    {
      apply(target, receiver, args) {
        check(receiver === proxyIterator && args.length === 0, "proxy receiver");
        return Reflect.apply(target, receiver, args);
      }
    }
  );
  const proxyIterator = {
    [Symbol.iterator]() {
      return this;
    },
    next
  };
  check(Object.is(sum(proxyIterator), -0), "callable proxy");
  const previous = Object.getOwnPropertyDescriptor(Number.prototype, Symbol.iterator);
  try {
    Object.defineProperty(Number.prototype, Symbol.iterator, {
      configurable: true,
      value() {
        check(this === 7, "primitive iterator receiver");
        let done = false;
        return {
          next() {
            const old = done;
            done = true;
            return { done: old, value: 43 };
          }
        };
      }
    });
    check(sum(7) === 43, "inherited primitive iterator");
  } finally {
    if (previous) {
      Object.defineProperty(Number.prototype, Symbol.iterator, previous);
    } else {
      delete Number.prototype[Symbol.iterator];
    }
  }
  return 43;
}

export function main() {
  print(probe());
}
