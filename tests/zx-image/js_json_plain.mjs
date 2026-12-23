import { print } from "ziran";
// Values just inside and outside what JSON handles as a whole: each must read and
// write as in Node whichever way it goes.
export function main() {
  let n = 0;
  const show = (work) => {
    let text;
    try {
      const result = work();
      text = typeof result === "string" ? result : String(result);
    } catch (error) {
      text = "throws " + (error instanceof TypeError ? "TypeError" : error instanceof SyntaxError ? "SyntaxError" : "other");
    }
    let units = "";
    for (let i = 0; i < text.length && i < 400; i++) {
      const c = text.charCodeAt(i);
      units += c > 31 && c < 127 ? text[i] : "<" + c.toString(16) + ">";
    }
    print(++n + " " + text.length + " " + units);
  };
  const write = (value, space) => show(() => JSON.stringify(value, undefined, space));

  const bare = Object.create(null);
  bare.a = 1;
  class Point {
    constructor() { this.x = 1; }
    get y() { return 2; }
  }
  class Named { toJSON(key) { return "named " + key; } }
  const getter = { a: 1, get b() { return this.a + 1; }, c: 3 };
  const hidden = Object.defineProperty({ a: 1 }, "b", { value: 2, enumerable: false });
  const holes = [1, , 3];
  const extra = [1, 2];
  extra.name = "x";
  const shared = { s: [1] };
  const cycle = { a: { b: [] } };
  cycle.a.b.push(cycle);
  const under = {};
  Object.defineProperty(under, "__proto__", { value: 5, enumerable: true, writable: true, configurable: true });
  const big = {};
  for (let i = 40; i; i--) big["k" + (i % 27)] = i;
  const ordered = { b: 1, 10: 2, a: 3, 2: 4, "-1": 5, "01": 6, 4294967295: 7, 4294967294: 8 };
  const values = [
    bare, new Point(), new Named(), { n: new Named() }, [new Named()], getter, hidden, holes, extra, [shared, shared],
    cycle, under, big, ordered, Object.freeze({ a: [1] }), Object.freeze([1, 2]), Object.seal({ a: 1 }),
    { [Symbol("s")]: 1, a: 2 }, { a: undefined, b: () => 1, c: Symbol("x"), d: null }, [undefined, () => 1, Symbol("x")],
    { a: undefined }, [{ a: undefined, b: 1 }], new Date(0), { d: new Date(86400000) }, new Map([[1, 2]]), new Set([1]), /x/g,
    new Error("no"), Object.assign(new Error("no"), { code: 5 }), Object(1), Object("s"), Object(true), [Object(2)],
    { a: Object("t") }, 5n, { a: 5n }, [Object(5n)], new Uint8Array([1, 2]), { a: new Uint8Array(2) }, "", "\ud800", "a\udc00b",
    "\u0000", "\u2028\u007f", "é\ud83d\ude00", { "\ud800": 1 }, { "é\n": "\\\"" }, 0, -0, [-0, 0], NaN, Infinity, [NaN, -Infinity],
    1e21, 1e-7, 123456789012, 268435455, 268435456, -268435456, -268435457, 0.1, 5e-324, 1.7976931348623157e308, true, null,
    undefined, () => 1, [], {}, [[]], [{}], { a: {} }, { a: [], b: {} }, [[[]], [[], []]]
  ];
  for (const value of values) {
    write(value);
    write(value, 2);
    write(value, "\t");
    write(value, "\u00e9-");
  }
  for (const size of [0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 1015, 1016, 4079, 4080, 4081, 4090, 4096, 5000]) {
    for (const piece of ["x", "é", "\n", "\"", "€", "\ud83d\ude00"]) {
      const text = piece.repeat(size), json = JSON.stringify(text);
      show(() => json.length + " " + (JSON.parse(json) === text) + " " + JSON.stringify([text, { a: text }]).length);
    }
  }
  let deep = "[".repeat(512) + "]".repeat(512);
  show(() => JSON.stringify(JSON.parse(deep)) === deep);
  deep = '{"a":'.repeat(511) + "[]" + "}".repeat(511);
  show(() => JSON.stringify(JSON.parse(deep)) === deep);

  const read = (text) => show(() => {
    const value = JSON.parse(text);
    const list = (v) => v && typeof v === "object"
      ? (Array.isArray(v) ? "A" : "O") + (Object.getPrototypeOf(v) === (Array.isArray(v) ? Array.prototype : Object.prototype)) +
        "(" + Object.keys(v).map((k) => k + "=" + list(v[k])).join(";") + ")"
      : typeof v + ":" + (Object.is(v, -0) ? "-0" : String(v));
    return list(value);
  });
  for (const text of [
    '{"a":1,"a":2}', '{"a":1,"b":2,"a":{"a":3}}', '{"__proto__":{"x":1}}', '{"__proto__":1,"__proto__":[2]}', '{"10":1,"2":2,"b":3,"1":4}',
    '{"constructor":1,"toString":2}', "-0", "0", "-0.0", "0e5", "-1", "1.5", "1e3", "1E+3", "1e-3", "12345678", "123456789",
    "-12345678", "9007199254740993", "123456789012345678901234567890", "0.1234567890123456789012345678901234567890",
    "1e400", "-1e400", "1e-400", "4.9e-324", "0.000001", "1.7976931348623157e308", "2.2250738585072014e-308", "0.1e1", "1.0",
    "01", "-", "+1", ".5", "1.", "1e", "1e+", "--1", "0x1", "NaN", "Infinity", "tru", "true ", " null", "nul", "falsey", "false", "truee",
    '"a', '"\\x"', '"\\u12"', '"\\u12g4"', '"\\u0041\\u00e9\\u20ac"', '"\\ud83d\\ude00"', '"\\ud83d"', '"\\ude00"', '"\\ud83dx"',
    '"\\ud83d\\ud83d\\ude00"', '"\\ud83d\\n"', '"a\nb"', '"a\tb"', '"\u0000"', '"a"\u0000', '1\u0000', '"\\b\\f\\n\\r\\t\\/\\\\\\""',
    '"\ud800"', '["\udc00",1]', '"\u2028"', "\ufeff1", "\u00a01", " \t\r\n[ 1 , 2 ] ", "", " ", "[", "]", "[1", "[1,", "[1,]", "[,1]",
    "[1 2]", "{", "}", '{"a"', '{"a":', '{"a":1', '{"a":1,', '{"a":1,}', "{a:1}", "{'a':1}", '{"a" 1}', '{"a":1 "b":2}', "{1:2}", "[}", "{]", "[1}",
    "1 2", "[] []", "[[],{}]", '{"":{"":[]}}', '{"a":{"b":{"c":[null,true,false,"x",-1.5e2]}}}', "/**/1", '"\\u005cud800"'
  ]) {
    read(text);
  }
  show(() => JSON.parse('{"a":[1,2]}', null).a[1]);
  show(() => JSON.parse('{"a":[1,2]}', (key, value) => typeof value === "number" ? value + 1 : value).a[1]);
  show(() => JSON.parse(5) + JSON.parse("5") + String(JSON.parse(null)));

  // What the prototypes hold counts for every value below them.
  Object.prototype.toJSON = function () { return "from the record parent"; };
  write({ a: 1 }); write([1]); write("s"); write(5); write([{ a: 1 }], 2);
  show(() => JSON.stringify(JSON.parse('{"a":1}')));
  delete Object.prototype.toJSON;
  Array.prototype.toJSON = function (key) { return "from the list parent " + key; };
  write({ a: [1] }); write([1]); write({ a: 1 });
  delete Array.prototype.toJSON;
  Object.prototype.toJSON = 5;
  write({ a: [1] });
  delete Object.prototype.toJSON;
  Object.prototype.inherited = 1;
  write({ a: [1] }); show(() => JSON.stringify(JSON.parse('{"inherited":2}')));
  delete Object.prototype.inherited;
  Object.defineProperty(Object.prototype, "trap", { set() { print("setter"); }, get() { return 1; }, configurable: true });
  show(() => JSON.stringify(JSON.parse('{"trap":2}')));
  delete Object.prototype.trap;
  write({ a: 1 });
  const child = Object.setPrototypeOf({ a: 1 }, { toJSON() { return "parent"; } });
  write(child); write([child]);
  write(Object.setPrototypeOf([1, 2], null)); write(Object.setPrototypeOf([1, 2], { x: 1 }));
  const seen = [];
  write({ a: 1, get b() { seen.push("b"); return 2; }, c: { toJSON(k) { seen.push(k); return 3; } } });
  print(seen.join());
  write(new Proxy({ a: 1 }, {})); write([new Proxy([1], {})]);
  write(new Proxy({ a: 1 }, { ownKeys() { return ["a"]; }, get(t, k) { return k === "toJSON" ? undefined : "got " + String(k); } }));
  const { proxy, revoke } = Proxy.revocable({}, {});
  revoke();
  write([proxy]);
}
