// Math.name(x) and the method itself must agree to the last bit.
import { print } from "ziran";

const values: any[] = [
  0,
  -0,
  0.5,
  -0.5,
  1,
  -1,
  1.5,
  2.5,
  -2.5,
  NaN,
  Infinity,
  -Infinity
];
values.push(5e-324, 1e308, -1e308, 2 ** 31, 2 ** 31 - 1, -(2 ** 31), -(2 ** 31) - 1);
values.push(
  2 ** 32,
  2 ** 32 - 1,
  2 ** 32 + 1.5,
  2 ** 52 + 0.5,
  2 ** 53,
  -(2 ** 53),
  2 ** 64
);
values.push(0.49999999999999994, -0.9, 16777217, 65504, 65520, 5.960464477539063e-8);
values.push(
  undefined,
  null,
  true,
  false,
  "3",
  " -2.5 ",
  "",
  "x",
  "0x1f",
  [],
  [7],
  [1, 2],
  {}
);
values.push({ valueOf: () => 4.5 }, { toString: () => "-9" }, new Date(77));
let state = 0x12345678;

function random() {
  state = (state * 1103515245 + 12345) % 2147483648;
  return state / 2147483648;
}

for (let i = 0; i < 300; i++) {
  values.push((random() - 0.5) * 10 ** (Math.floor(random() * 40) - 20));
}
const bits = new DataView(new ArrayBuffer(8));

function text(call: () => unknown): string {
  try {
    const value = call();
    if (typeof value !== "number") {
      return typeof value;
    }
    bits.setFloat64(0, value);
    return bits.getUint32(0).toString(16) + ":" + bits.getUint32(4).toString(16);
  } catch (error) {
    return String(error);
  }
}

let count = 0;
let failed = 0;

function same(name: string, direct: () => unknown, method: () => unknown) {
  const a = text(direct);
  const b = text(method);
  count++;
  if (a !== b && failed++ < 20) {
    print(name + ": " + a + " instead of " + b);
  }
}

const methods: any = Math;
for (const x of values) {
  same(
    "abs " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.abs(x),
    () => methods["abs"](x)
  );
  same(
    "acos " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.acos(x),
    () => methods["acos"](x)
  );
  same(
    "acosh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.acosh(x),
    () => methods["acosh"](x)
  );
  same(
    "asin " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.asin(x),
    () => methods["asin"](x)
  );
  same(
    "asinh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.asinh(x),
    () => methods["asinh"](x)
  );
  same(
    "atan " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.atan(x),
    () => methods["atan"](x)
  );
  same(
    "atanh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.atanh(x),
    () => methods["atanh"](x)
  );
  same(
    "cbrt " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.cbrt(x),
    () => methods["cbrt"](x)
  );
  same(
    "ceil " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.ceil(x),
    () => methods["ceil"](x)
  );
  same(
    "clz32 " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.clz32(x),
    () => methods["clz32"](x)
  );
  same(
    "cos " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.cos(x),
    () => methods["cos"](x)
  );
  same(
    "cosh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.cosh(x),
    () => methods["cosh"](x)
  );
  same(
    "exp " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.exp(x),
    () => methods["exp"](x)
  );
  same(
    "expm1 " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.expm1(x),
    () => methods["expm1"](x)
  );
  same(
    "floor " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.floor(x),
    () => methods["floor"](x)
  );
  same(
    "fround " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.fround(x),
    () => methods["fround"](x)
  );
  same(
    "f16round " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.f16round(x),
    () => methods["f16round"](x)
  );
  same(
    "log " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.log(x),
    () => methods["log"](x)
  );
  same(
    "log10 " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.log10(x),
    () => methods["log10"](x)
  );
  same(
    "log1p " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.log1p(x),
    () => methods["log1p"](x)
  );
  same(
    "log2 " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.log2(x),
    () => methods["log2"](x)
  );
  same(
    "round " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.round(x),
    () => methods["round"](x)
  );
  same(
    "sign " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.sign(x),
    () => methods["sign"](x)
  );
  same(
    "sin " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.sin(x),
    () => methods["sin"](x)
  );
  same(
    "sinh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.sinh(x),
    () => methods["sinh"](x)
  );
  same(
    "sqrt " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.sqrt(x),
    () => methods["sqrt"](x)
  );
  same(
    "tan " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.tan(x),
    () => methods["tan"](x)
  );
  same(
    "tanh " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.tanh(x),
    () => methods["tanh"](x)
  );
  same(
    "trunc " + typeof x + String(typeof x === "object" ? "" : x),
    () => Math.trunc(x),
    () => methods["trunc"](x)
  );
}
for (let i = 0; i < values.length; i++) {
  for (let j = i < 45 ? 0 : i; j < (i < 45 ? 45 : i + 6) && j < values.length; j++) {
    const x = values[i];
    const y = values[j];
    same(
      "atan2 " + i + " " + j,
      () => Math.atan2(x, y),
      () => methods["atan2"](x, y)
    );
    same(
      "hypot " + i + " " + j,
      () => Math.hypot(x, y),
      () => methods["hypot"](x, y)
    );
    same(
      "imul " + i + " " + j,
      () => Math.imul(x, y),
      () => methods["imul"](x, y)
    );
    same(
      "max " + i + " " + j,
      () => Math.max(x, y),
      () => methods["max"](x, y)
    );
    same(
      "min " + i + " " + j,
      () => Math.min(x, y),
      () => methods["min"](x, y)
    );
    same(
      "pow " + i + " " + j,
      () => Math.pow(x, y),
      () => methods["pow"](x, y)
    );
  }
}
// Both arguments are converted, in order, and only once.
const order: string[] = [];
const noted = (name: string, value: number): any => ({
  valueOf() {
    order.push(name);
    return value;
  }
});
Math.max(noted("a", 1), noted("b", 2));
Math.pow(noted("c", NaN), noted("d", 2));
const random_value = Math.random();
if (order.join("") !== "abcd" || !(random_value >= 0 && random_value < 1)) {
  failed++;
  print("order " + order.join(""));
}
// A replaced method counts, however the program reaches it, and so does its removal.
const alias: any = Math;
const original = alias.floor;
alias.floor = function (this: unknown, x: number) {
  return this === Math ? x + 100 : -1;
};
const changed = Math.floor(2.5);
delete alias.floor;
let missing = "";
try {
  Math.floor(2.5);
} catch (error) {
  missing = (error as Error).name;
}
alias.floor = original;
{
  const Math = { floor: (x: number) => x * 2 };
  if (Math.floor(2.5) !== 5) {
    failed++;
    print("shadowed");
  }
}
if (changed !== 102.5 || missing !== "TypeError" || Math.floor(2.5) !== 2) {
  failed++;
  print("replaced " + changed + " " + missing);
}
// JavaScript reads the method before the arguments: a method replaced while
// an argument runs is not the one called.
{
  const cos = Math.cos;
  const swap = (): number => {
    (Math as any).cos = () => "replaced";
    return 0;
  };
  const counted = { n: 0, valueOf(): number { this.n++; (Math as any).sin = () => "late"; return 0; } };
  const sin = Math.sin;
  const results = [Math.cos(swap()), Math.sin(counted as any), Math.max(1, (Math as any).cos(0) === "replaced" ? 2 : 3)];
  (Math as any).cos = cos;
  (Math as any).sin = sin;
  if (results[0] !== 1 || results[1] !== 0 || results[2] !== 2 || counted.n !== 1) {
    failed++;
    print("argument order " + results.join(" ") + " " + counted.n);
  }
}
// The same through a property read: a getter may replace the method too.
{
  const abs = Math.abs;
  const point = {
    get x() {
      (Math as any).abs = () => "replaced";
      return -4;
    }
  };
  const first = Math.abs(point.x);
  (Math as any).abs = abs;
  if (first !== 4) {
    failed++;
    print("getter argument " + first);
  }
}
print(failed ? "FAILED " + failed : "Math calls: " + count + " results equal PASS");
