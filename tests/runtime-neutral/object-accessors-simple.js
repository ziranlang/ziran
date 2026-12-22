export function main() {
  const value = {};
  const getter = function () {
    return 5;
  };
  value.__defineGetter__("x", getter);
  const literal = value["__lookupGetter__"];
  const suffix = "Getter__";
  const computed = value["__lookup" + suffix];
  console.log(
    value.x,
    literal.call(value, "x") === getter,
    computed.call(value, "x") === getter
  );
}
