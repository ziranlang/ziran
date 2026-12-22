import { print } from "ziran";
import { test } from "./boxed.c";

const kinds = [2, 32, 114, 128, 177];

function row(value: unknown): string {
  return kinds.map((kind) => (test(value, kind) ? "1" : "0")).join("");
}

class Tagged {
  get [Symbol.toStringTag]() {
    return "Number";
  }
}

export function main() {
  const values: [unknown, string][] = [
    ["text", "10000"],
    [5, "01000"],
    [7n, "00100"],
    [Symbol("s"), "00010"],
    [false, "00001"]
  ];
  let wrong = 0;
  let asked = 0;
  const count = () => {
    asked++;
    return undefined;
  };
  const check = (name: string, value: unknown, expected: string) => {
    const actual = row(value);
    if (actual !== expected) {
      print(name + ": " + actual + " instead of " + expected);
      wrong++;
    }
  };
  for (const [value, expected] of values) {
    const name = typeof value;
    check(name + " itself", value, "00000");
    check(name + " object", Object(value), expected);
    check(
      name + " with another prototype",
      Object.setPrototypeOf(Object(value), Object.prototype),
      expected
    );
    check(
      name + " without prototype",
      Object.setPrototypeOf(Object(value), null),
      expected
    );
    check(name + " child", Object.create(Object(value) as object), "00000");
    const tagged = Object(value) as object;
    Object.defineProperty(tagged, Symbol.toStringTag, { value: "Boolean" });
    check(name + " with a tag", tagged, expected);
    const watchedBox = Object.setPrototypeOf(Object(value), {
      get toJSON() {
        return count();
      }
    });
    check(name + " with a watched prototype", watchedBox, expected);
  }
  const watched = new Proxy(new Number(1), {
    get: count,
    getPrototypeOf: () => (asked++, null),
    has: () => (asked++, false)
  });
  check("proxy", watched, "00000");
  const long: unknown[] = Array.from({ length: 1000 });
  Object.defineProperty(long, 500, { get: count, enumerable: true });
  check("array", long, "00000");
  check("array with a method", Object.assign([1], { toJSON: count }), "00000");
  check("child of a proxy", Object.create(watched as object), "00000");
  for (const [value, expected] of values) {
    const child = Object.setPrototypeOf(Object(value), watched as object);
    check(typeof value + " under a proxy", child, expected);
  }
  check("method", { toJSON: count }, "00000");
  check("inherited method", Object.create({ toJSON: count }), "00000");
  for (const name of ["toJSON", Symbol.toStringTag]) {
    const own = Object.defineProperty({}, name, { get: count });
    check("getter " + String(name), own, "00000");
    check("inherited getter " + String(name), Object.create(own), "00000");
  }
  const watchedFields = {
    get a() {
      return count();
    },
    get toString() {
      return count();
    },
    get valueOf() {
      return count();
    }
  };
  check("getters", watchedFields, "00000");
  const loop: { self?: unknown } = {};
  loop.self = loop;
  check("loop", loop, "00000");
  for (const value of [
    {},
    [],
    () => 1,
    new Date(0),
    new Map(),
    new Tagged(),
    null,
    undefined
  ]) {
    check("other", value, "00000");
  }
  print(wrong || asked ? "FAIL " + wrong + " " + asked : "PASS boxed values");
}
