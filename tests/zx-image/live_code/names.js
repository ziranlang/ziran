// Parts of the engine that only a name put together at run time reaches.
const join = (...parts) => parts.join("");
const show = (name, run) => {
  let result;
  try {
    result = run();
  } catch (error) {
    result = `${error.name}: ${error.message}`;
  }
  console.log(
    name,
    typeof result === "object" ? JSON.stringify(result) : String(result)
  );
};
const list = [5, 3, 9, 1];
const text = "the quick brown fox";
const call = (value, name, ...rest) => value[join(...name.split("-"))](...rest);

show("sort", () => call(list.slice(), "so-rt"));
show("map", () => call(list, "m-ap", (x) => x * 2));
show("reduceRight", () => call(list, "reduce-Right", (a, b) => a - b));
show("flatMap", () => call(list, "flat-Map", (x) => [x, [x]]));
show("copyWithin", () => call(list.slice(), "copy-Within", 0, 2));
show("toSpliced", () => call(list, "to-Spliced", 1, 1, 7, 8));
show("entries", () => [...call(list, "entr-ies")]);
show("padStart", () => call(text, "pad-Start", 25, "*"));
show("codePointAt", () => call(text, "codePoint-At", 4));
show("lastIndexOf", () => call(text, "last-Index-Of", "o"));
show("toString", () => call(255, "to-String", 16));
show("toFixed", () => call(1.005, "to-Fixed", 2));
show("toPrecision", () => call(1234.5678, "to-Precision", 6));

for (const name of ["atan2", "hypot", "cbrt", "log1p", "fround", "clz32", "sinh"]) {
  show(name, () => Math[join(name)](2, 3));
}
show("json", () => JSON[join("string", "ify")]({ a: [1, null] }));
show("parse", () => JSON[join("pa", "rse")]('{"a":[1,2]}').a[1]);
show("group", () =>
  Object[join("group", "By")](list, (x) => (x > 4 ? "big" : "small"))
);
show("own", () => Object[join("getOwnProperty", "Names")]({ x: 1, y: 2 }));
show(
  "symbols",
  () => Reflect[join("own", "Keys")]({ [Symbol.iterator]: 1, a: 2 }).length
);
show("freeze", () => Object[join("is", "Frozen")](Object[join("fre", "eze")]({})));
show("proxy", () => {
  const watched = new Proxy({}, { get: (target, key) => `<${String(key)}>` });
  return watched[join("any", "thing")];
});
show("eval", () => (0, eval)("[3, 1, 2].sort().concat([Math.max(4, 5)]).join('-')"));
show("Function", () =>
  new Function("a", "b", "return a.repeat(b).toUpperCase()")("ab", 2)
);
show("missing", () => call(list, "no-such-method"));
show("prototype", () => Object.getOwnPropertyNames(Array.prototype).length > 30);
