// Reflect.name(...) and the method itself must agree, including for errors.
import { print } from "ziran";

const symbol = Symbol("s");
class Base {
  get own(): unknown {
    return this;
  }
  method() {
    return 1;
  }
}
const frozen = Object.freeze({ a: 1 });
const proxy = new Proxy({ a: 5 } as any, {
  get: (target, key, receiver) => [String(key), receiver === proxy, target[key]].join(),
  has: (_, key) => key === "yes",
  set: (target, key, value) => ((target[key] = value), value !== 3)
});
const targets: any[] = [
  { a: 1, 7: 2, [symbol]: 3 },
  [1, 2, 3],
  new Base(),
  frozen,
  proxy
];
targets.push(
  (x: number) => x,
  new Map([[1, 2]]),
  new Date(5),
  4,
  "text",
  null,
  undefined
);
const keys: any[] = [
  "a",
  "own",
  "method",
  "length",
  "yes",
  "",
  7,
  1,
  symbol,
  null,
  undefined
];
keys.push({ toString: () => "a" }, [1], true, -0, 1.5, "0");
const text = (value: any): string =>
  typeof value === "symbol" || typeof value === "function"
    ? typeof value
    : value !== null && typeof value === "object"
      ? "object" + targets.indexOf(value)
      : typeof value + String(value);

function outcome(call: () => unknown): string {
  try {
    return text(call());
  } catch (error) {
    return String(error);
  }
}

let count = 0;
let failed = 0;

function same(name: string, direct: () => unknown, method: () => unknown) {
  const a = outcome(direct);
  const b = outcome(method);
  count++;
  if (a !== b && failed++ < 20) {
    print(name + ": " + a + " instead of " + b);
  }
}

const methods: any = Reflect;
targets.forEach((target, i) => {
  for (const key of keys) {
    const at = i + " " + text(key);
    same(
      "get " + at,
      () => Reflect.get(target, key),
      () => methods["get"](target, key)
    );
    same(
      "has " + at,
      () => Reflect.has(target, key),
      () => methods["has"](target, key)
    );
    for (const value of [3, "v", undefined]) {
      same(
        "set " + at,
        () => String(Reflect.set(target, key, value)) + text(target?.[key]),
        () => String(methods["set"](target, key, value)) + text(target?.[key])
      );
    }
  }
  const list = [2, 3];
  same(
    "apply " + i,
    () => Reflect.apply(target, 1, list),
    () => methods["apply"](target, 1, list)
  );
});
const sum = function (this: any, ...rest: number[]) {
  return rest.reduce((a, b) => a + b, this.start);
};
for (const list of [[], [1, 2], { length: 2, 0: 5, 1: 6 }, null, 3] as any[]) {
  const start = { start: 10 };
  same(
    "sum",
    () => Reflect.apply(sum, start, list),
    () => methods["apply"](sum, start, list)
  );
}
const original = methods.get;
methods.get = function (this: unknown, _: unknown, key: string) {
  return this === Reflect ? "changed " + key : "";
};
if (Reflect.get(frozen, "a") !== ("changed a" as any)) {
  failed++;
  print("replaced");
}
methods.get = original;
const replacing = () => {
  methods.get = () => "late";
  return "a";
};
if (Reflect.get(frozen, replacing()) !== original.call(Reflect, frozen, "a")) {
  failed++;
  print("argument order");
}
methods.get = original;
print(failed ? "FAILED " + failed : "Reflect calls: " + count + " results equal PASS");
