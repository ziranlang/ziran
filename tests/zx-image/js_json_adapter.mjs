import { print } from "ziran";
import {
  installJSON,
  getJSON,
  parseSafe,
  stringifyValue
} from "../../modules/javascript/json.c";

installJSON(
  Symbol.toPrimitive,
  Symbol.toStringTag,
  SyntaxError,
  Object.freeze,
  Number.prototype.valueOf,
  String.prototype.valueOf,
  Boolean.prototype.valueOf,
  BigInt.prototype.valueOf,
  new WeakMap()
);
const J = getJSON();

export function main() {
  for (const text of ['{"__proto__":1,"x":[true,null]}', "-0", "null", "", "{", "1x"]) {
    const result = parseSafe(text);
    print(result.ok);
    print(J.stringify(result.value));
    print(typeof result.error === "string" && result.error.length > 0 !== result.ok);
  }
  print(stringifyValue({ toJSON: () => [1, "portable"] }));
  for (const value of [
    5e-324, -5e-324, 2.2250738585072014e-308, 1.7976931348623157e308, 1e-7, 1e-6, 1e-5,
    1e20, 1e21, 1e22, 0.0000010000000000000002, 0.9999999999999999, 1.0000000000000002,
    1000000000000000100, 9007199254740991, 9007199254740992, -2147483648
  ]) {
    print(J.stringify(value));
    print(J.stringify({ [value]: true }, [value]));
    print(J.parse(value));
  }
  for (const exponent of [-1074, -1022, -999, -100, -1, 0, 1, 52, 53, 99, 999, 1023]) {
    const value = 1.2345678901234567 * Math.pow(2, exponent);
    print(J.stringify(value));
    print(J.stringify(-value));
  }
  const values = [
    null,
    true,
    false,
    0,
    -0,
    1.5,
    1e30,
    NaN,
    Infinity,
    'a\n\t\u0000"\\',
    "\ud800",
    "\udc00",
    "😀",
    [],
    {},
    [undefined, function () {}, Symbol("x"), NaN],
    { b: 2, a: [1, "x"], absent: undefined },
    new Number(3),
    new String("xy"),
    new Boolean(false)
  ];
  for (const value of values) {
    print(J.stringify(value));
  }
  print(J.stringify({ a: 1, b: 2, c: 3 }, ["b", "a", "b", new String("c")], 2.9));
  print(J.stringify([1, { a: 3 }], null, "."));
  print(
    J.stringify({ a: 2, b: 3 }, function (key, value) {
      return key === "b" ? undefined : value;
    })
  );
  print(
    J.stringify({
      toJSON(key) {
        return [key, 7];
      }
    })
  );
  print(
    J.stringify({
      a: {
        toJSON(key) {
          return key;
        }
      }
    })
  );
  const calls = [];
  const parsed = J.parse(
    '{"a":9007199254740993,"b":[true,null,"x"],"a":4}',
    function (key, value, context) {
      calls.push([key, context.source === undefined ? "-" : context.source]);
      return key === "0" ? undefined : value;
    }
  );
  print(J.stringify(parsed));
  print(J.stringify(calls));
  print(J.stringify(J.parse('{"__proto__":{"x":2},"constructor":3}')));
  print(Object.getPrototypeOf(J.parse('{"__proto__":1}')) === Object.prototype);
  print(J.stringify(J.parse('[-0,1e400,"\\ud800",{}]')));
  for (const text of ["", "01", "[1,]", '{"a":}', "NaN", "true false"]) {
    try {
      J.parse(text);
      print("accepted invalid JSON");
    } catch (error) {
      print(error instanceof SyntaxError);
    }
  }
  const cyclic = {};
  cyclic.self = cyclic;
  for (const value of [1n, Object(1n), cyclic]) {
    try {
      J.stringify(value);
      print("accepted invalid value");
    } catch (error) {
      print(error instanceof TypeError);
    }
  }
  print(J.stringify({ a: 1 }, null, new Number(2)));
  const raw = J.rawJSON("9007199254740993");
  print(J.isRawJSON(raw));
  print(J.isRawJSON({ rawJSON: "1" }));
  print(Object.getPrototypeOf(raw) === null);
  print(Object.isFrozen(raw));
  print(J.stringify({ raw }));
  for (const text of [" 1", "1 ", "{}", "[]", "bad"]) {
    try {
      J.rawJSON(text);
      print("accepted invalid raw");
    } catch (error) {
      print(error instanceof SyntaxError);
    }
  }
  const events = [];
  const key = new Number(1);
  key[Symbol.toPrimitive] = function (hint) {
    events.push(hint);
    return "a";
  };
  print(J.stringify({ a: 1 }, [key]));
  print(J.stringify(events));
  const n = new Number(1);
  n.valueOf = function () {
    events.push("valueOf");
    return 3;
  };
  print(J.stringify(n));
  const gap = new String(" ");
  gap.toString = function () {
    events.push("gap");
    return "..";
  };
  print(J.stringify({ a: 1 }, null, gap));
  print(J.stringify(events));
  let getterCalls = 0;
  const obj = {
    get a() {
      getterCalls++;
      return 2;
    }
  };
  print(J.stringify(obj));
  print(getterCalls);
  const touched = [];
  const replace = function (key, value) {
    touched.push(key);
    if (key === "a") {
      this.b = 9;
    }
    return value;
  };
  print(J.stringify({ a: 1, b: 2 }, replace));
  print(J.stringify(touched));
  const restored = J.parse('{"a":1,"b":2}', function (key, value, context) {
    if (key === "a") {
      this.b = 8;
    }
    if (key === "b") {
      return context.source === undefined ? value : 99;
    }
    return value;
  });
  print(J.stringify(restored));
  const frozenMethods = [
    J.parse.name,
    J.parse.length,
    J.stringify.length,
    Object.keys(J).length,
    Object.prototype.toString.call(J)
  ];
  print(J.stringify(frozenMethods));
  for (const method of [J.parse, J.rawJSON]) {
    try {
      method(Symbol("text"));
      print("accepted a symbol");
    } catch (error) {
      print(error instanceof TypeError);
    }
  }
  for (let i = 0; i < 40; i++) {
    const value = {
      index: i,
      value: (i - 23) * 1234.56789,
      text: String.fromCharCode(i, 0xd800 + i, 0xdc00 + i)
    };
    print(J.stringify(J.parse(J.stringify(value))));
  }
}
