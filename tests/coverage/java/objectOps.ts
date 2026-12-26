import type { Case } from "./cases.ts";

export const objectOps: Case[] = [];
const obj = "java.lang.Object",
  str = "java.lang.String",
  supplier = "java.util.function.Supplier",
  owner = "java.util.Objects";

function check(sig: string, args: string, setup = "") {
  const api = owner + "." + sig;
  objectOps.push({
    api,
    section: "",
    id: "objects-" + api,
    batch: true,
    setup,
    expression: `${owner}.${sig.split("(")[0]}(${args})`
  });
}

check("isNull(" + obj + ")", "null");
check("nonNull(" + obj + ")", '"valid"');
check(`equals(${obj},${obj})`, '"orange","plum"');
check(`deepEquals(${obj},${obj})`, "new int[]{3,5,8},new int[]{3,5,8}");
check(
  `compare(${obj},${obj},java.util.Comparator)`,
  '"fig","cherry",c',
  "java.util.Comparator<String> c=(a,b)->a.length()-b.length();"
);
check(`hashCode(${obj})`, '"kiwi"');
check(`hash(${obj}[])`, '"pear",null,"fig"');
check(`toString(${obj})`, "null");
check(`toString(${obj},${str})`, 'null,"missing"');
check(`requireNonNull(${obj})`, '"plum"');
check(`requireNonNull(${obj},${str})`, '"fig","no fruit"');
check(`requireNonNullElse(${obj},${obj})`, 'null,"banana"');
for (const method of ["requireNonNull", "requireNonNullElseGet"]) {
  check(
    `${method}(${obj},${supplier})`,
    (method === "requireNonNull" ? '"pear"' : "null") + ",f",
    supplier + '<String> f=()->"lime";'
  );
}
for (const [name, args] of [
  ["checkIndex", "3,5"],
  ["checkFromToIndex", "2,7,8"],
  ["checkFromIndexSize", "4,2,6"]
]) {
  check(
    `${name}(${args
      .split(",")
      .map(() => "int")
      .join(",")})`,
    args
  );
  check(
    `${name}(${args
      .split(",")
      .map(() => "long")
      .join(",")})`,
    args.replace(/^\d+/, (x) => `Long.parseLong("${x}")`)
  );
}
