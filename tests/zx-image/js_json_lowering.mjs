import { print } from "ziran";

function shadow(JSON) {
  return JSON.parse("ignored");
}

export function main() {
  const J = JSON;
  print(J === JSON);
  print(J === globalThis.JSON);
  print(J === globalThis["JSON"]);
  print(J.parse("1e400") === Infinity);
  print(J.parse("-1e400") === -Infinity);
  print(Object.is(J.parse("-0"), -0));
  print(J.parse('{"__proto__":7,"x":1,"x":2}').x);
  print(Object.prototype.hasOwnProperty.call(J.parse('{"__proto__":7}'), "__proto__"));
  const parse = J.parse;
  print(parse("[1,true,null]")[0]);
  print(J.stringify({ a: 1, b: undefined, c: [undefined, NaN] }));
  print(
    J.stringify({
      toJSON() {
        return ["portable", 3];
      }
    })
  );
  print(J.parse('{"a":1,"b":2}', (key, value) => (key === "a" ? undefined : value)).a);
  try {
    J.parse("[1,]");
  } catch (error) {
    print(error.name);
  }
  print(
    shadow({
      parse() {
        return "local";
      }
    })
  );
  const realm = globalThis;
  const key = ["J", "S", "O", "N"].join("");
  print(realm[key] === J);
  print(realm[key].parse('{"dynamic":9}').dynamic);
}
