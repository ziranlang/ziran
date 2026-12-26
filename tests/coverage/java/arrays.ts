import type { Case } from "./cases.ts";

export const arrays: Case[] = [];

// Observe every slot including untouched range boundaries and padded copies.
// Integer observations keep JVM binary32 rendering out of the oracle.
for (const type of [
  "byte",
  "short",
  "int",
  "long",
  "char",
  "float",
  "double",
  "boolean",
  "String"
]) {
  const object = type === "String";
  const bool = type === "boolean";
  const element = object ? "java.lang.Object" : type;
  const array = `${element}[]`;
  const value = (n: number) =>
    object
      ? `"v${n + 20}"`
      : bool
        ? `${n > 0}`
        : type === "char"
          ? `'${String.fromCharCode(70 + n)}'`
          : type === "long"
            ? `${n * 4294967297}L`
            : type === "int"
              ? `${n}`
              : `(${type})${n}`;
  const literal = (ns: number[]) => `new ${type}[]{${ns.map(value).join(",")}}`;
  const source = literal([4, -2, 1, 3, -4]);
  const other = literal([4, -2, -1, 3, 2]);
  const sorted = literal([-4, -2, 1, 3, 4]);
  const inspect = (name: string, n: number) =>
    Array.from({ length: n }, (_, i) => {
      const slot = `${name}[${i}]`;
      if (object) {
        return `(${slot}==null?"nil":${slot})`;
      }
      if (bool) {
        return `(${slot}?1:0)`;
      }
      if (type === "long") return slot;
      return `(int)${slot}`;
    }).join('+"/"+');
  function check(signature: string, expression: string, setup = "") {
    const api = `java.util.Arrays.${signature}`;
    arrays.push({
      api,
      id: `arrays-${api}`,
      batch: true,
      section: "",
      expression,
      setup
    });
  }
  for (const part of [false, true]) {
    const indices = part ? ",int,int" : "";
    const range = part ? ",1,4" : "";
    for (const name of [
      "equals",
      "mismatch",
      "compare",
      ...(["byte", "short", "int", "long"].includes(type) ? ["compareUnsigned"] : [])
    ]) {
      const param = object && name === "compare" ? "java.lang.Comparable[]" : array;
      const pair = `${source}${range},${other}${range}`;
      const same = `${source}${range},${source}${range}`;
      check(
        `${name}(${param}${indices},${param}${indices})`,
        `java.util.Arrays.${name}(${pair})+"/"+java.util.Arrays.${name}(${same})`
      );
    }
    check(
      `fill(${array}${indices},${element})`,
      inspect("a", 5),
      `${type}[] a=${source};java.util.Arrays.fill(a${range},${value(2)});`
    );
    if (!bool) {
      for (const name of ["sort", "parallelSort"]) {
        const param =
          object && name === "parallelSort" ? "java.lang.Comparable[]" : array;
        check(
          `${name}(${param}${indices})`,
          inspect("a", 5),
          `${type}[] a=${source};java.util.Arrays.${name}(a${range});`
        );
      }
      const search = (n: number) =>
        `java.util.Arrays.binarySearch(${sorted}${range},${value(n)})`;
      check(
        `binarySearch(${array}${indices},${element})`,
        `${search(3)}+"/"+${search(2)}`
      );
    }
  }
  check(
    `copyOf(${array},int)`,
    inspect("a", 7),
    `${type}[] a=java.util.Arrays.copyOf(${source},7);`
  );
  check(
    `copyOfRange(${array},int,int)`,
    inspect("a", 5),
    `${type}[] a=java.util.Arrays.copyOfRange(${source},2,7);`
  );
  if (["float", "double"].includes(type)) {
    const values = `new ${type}[]{(${type})-0.0,(${type})0.0,(${type})1.25,(${type})-123.456,(${type})(0.0/0.0)}`;
    check(`hashCode(${array})`, `java.util.Arrays.hashCode(${values})`);
  } else {
    check(`hashCode(${array})`, `java.util.Arrays.hashCode(${source})`);
    check(`toString(${array})`, `java.util.Arrays.toString(${source})`);
  }
}
