import { print } from "ziran";

// The same made-up values and broken texts everywhere: records with hooks, getters,
// boxed values and odd names, lone surrogates, zero characters and every escape.
let seed = 12345;
const rnd = (n) => {
  seed = (Math.imul(seed, 1103515245) + 12345) & 2147483647;
  return (seed >> 8) % n;
};
const bits = new Float64Array(1),
  words = new Uint32Array(bits.buffer);
const num = () => {
  const k = rnd(7);
  if (k < 2) return rnd(1e5) - 5e4;
  if (k === 2) return (rnd(1e6) - 5e5) / 777;
  if (k === 3) {
    words[0] = rnd(1 << 22) * 1024 + rnd(1024);
    words[1] = rnd(1 << 22) * 1024 + rnd(1024);
    return bits[0];
  }
  if (k === 4)
    return [
      0,
      -0,
      NaN,
      Infinity,
      -Infinity,
      1e21,
      1e-7,
      123456789012,
      4294967296,
      4294967295,
      -4294967296,
      5e-324,
      17976931348623157e292
    ][rnd(13)];
  return rnd(1e6) * rnd(1e6);
};
const parts = [
  "a",
  "name",
  "\xF1",
  "\u20AC",
  "\u{1F600}",
  "\uD800",
  "\uDC00",
  '"',
  "\\",
  "\n",
  "	",
  "\r",
  "\b",
  "\f",
  "\0",
  "",
  "\x7F",
  "\u2028",
  "\uFFFD",
  "/",
  " ",
  "long text here ",
  "\uD83D",
  "\uE000",
  "\uD7FF"
];
const str = () => {
  let s = "";
  for (let i = rnd(9); i > 0; i--) s += parts[rnd(rnd(2) ? 3 : parts.length)];
  return s;
};
class Box {
  constructor(v) {
    this.v = v;
  }
  v;
  toJSON(key) {
    return typeof this.v === "object" ? { k: key } : [key, this.v];
  }
}
const names = [
  "id",
  "name",
  "__proto__",
  "toString",
  "constructor",
  "0",
  "10",
  "2",
  "\xF1",
  "",
  "toJSON2",
  "valueOf"
];
const make = (d) => {
  const k = rnd(d > 0 ? 16 : 10);
  switch (k) {
    case 0:
    case 1:
      return num();
    case 2:
    case 3:
      return str();
    case 4:
      return rnd(2) === 1;
    case 5:
      return null;
    case 6:
      return void 0;
    case 7:
      return [new Number(num()), new String(str()), new Boolean(rnd(2) === 1)][rnd(3)];
    case 8:
      return new Date(rnd(1e9) * 1e3);
    case 9:
      return [
        () => 1,
        /* @__PURE__ */ Symbol("x"),
        new Box(num()),
        /* @__PURE__ */ new Map([[1, 2]]),
        new Uint8Array([1, 2, rnd(9)]),
        /x/
      ][rnd(6)];
  }
  if (k < 13) {
    const a = [];
    for (let i = rnd(5); i > 0; i--) a.push(make(d - 1));
    if (rnd(9) === 0) a.length += 1;
    return a;
  }
  const o = {};
  for (let i = rnd(6); i > 0; i--) {
    const n = rnd(3) ? names[rnd(names.length)] : str();
    if (n === "__proto__")
      Object.defineProperty(o, n, {
        value: make(d - 1),
        enumerable: true,
        configurable: true,
        writable: true
      });
    else o[n] = make(d - 1);
  }
  if (rnd(8) === 0)
    Object.defineProperty(o, "got", {
      get() {
        return "g" + str().length;
      },
      enumerable: true
    });
  if (rnd(8) === 0) Object.defineProperty(o, "hidden", { value: 1, enumerable: false });
  return rnd(12) === 0 ? new Proxy(o, {}) : o;
};
const boxes = () => {
  const list = [
    new Number(5),
    new String("q"),
    new Boolean(true),
    Object(1n),
    Object(/* @__PURE__ */ Symbol("s"))
  ];
  return list.concat(
    list.map((v) => Object.setPrototypeOf(Object(v.valueOf()), Object.prototype)),
    Object.create(Number.prototype)
  );
};
const show = (v) => {
  if (typeof v === "string") {
    let s = "s";
    for (let i = 0; i < v.length; i++) s += v.charCodeAt(i).toString(16) + ".";
    return s;
  }
  if (Array.isArray(v)) return "[" + v.map(show).join() + "]";
  if (v && typeof v === "object")
    return (
      "{" +
      Object.keys(v)
        .map((k) => show(k) + ":" + show(v[k]))
        .join() +
      "}"
    );
  return Object.is(v, -0) ? "-0" : String(v);
};
const attempt = (f) => {
  try {
    return show(f());
  } catch (e) {
    return e instanceof SyntaxError
      ? "syntax"
      : e instanceof TypeError
        ? "type"
        : "other";
  }
};
const junk = [
  '"',
  "\\",
  "{",
  "}",
  "[",
  "]",
  ",",
  ":",
  "0",
  "-",
  ".",
  "e",
  "+",
  "t",
  "\\u12",
  "\\ud83d\\ude00",
  "\\ud83d",
  "\\u0041",
  "\\/",
  " ",
  "\n",
  "\0",
  "\xF1",
  "null",
  "true",
  "\uD800",
  "\uFFFD",
  "1.5e3"
];
export function main() {
  for (let i = 0; i < 160; i++) {
    const v = make(4),
      gap = [void 0, 2, "	", " \uD800", "\u2192", 20, new Number(3)][rnd(7)];
    const t = attempt(() => JSON.stringify(v));
    print(i + "a " + t);
    print(i + "b " + attempt(() => JSON.stringify(v, null, gap)));
    if (i % 3 === 0)
      print(
        i +
          "c " +
          attempt(() =>
            JSON.stringify(
              v,
              (k, x) => (typeof x === "number" ? x + 1 : k === "id" ? void 0 : x),
              1
            )
          )
      );
    if (i % 5 === 0)
      print(
        i +
          "d " +
          attempt(() => JSON.stringify(v, ["id", "name", 0, new String("\xF1")]))
      );
    let text = "";
    try {
      text = JSON.stringify(v) ?? "1";
    } catch {
      text = "[1]";
    }
    print(i + "e " + attempt(() => JSON.parse(text)));
    for (let j = 0; j < 4; j++) {
      const at = rnd(text.length + 1);
      const bad = text.slice(0, at) + junk[rnd(junk.length)] + text.slice(at + rnd(3));
      print(i + "f " + attempt(() => JSON.parse(bad)));
    }
    if (i % 4 === 0)
      print(
        i +
          "g " +
          attempt(() =>
            JSON.parse(text, function (k, x, c) {
              return k === "name" ? void 0 : typeof x === "number" ? c.source : x;
            })
          )
      );
  }
  for (const v of boxes())
    print(
      "box " +
        attempt(() => JSON.stringify([v])) +
        attempt(() => JSON.stringify([1], null, v))
    );
  const loop = [];
  loop.push({ loop });
  print(attempt(() => JSON.stringify(loop)));
  print(
    attempt(() => JSON.stringify({ a: 1n })) +
      attempt(() =>
        JSON.stringify({
          toJSON() {
            throw new Error("mine");
          }
        })
      )
  );
}
