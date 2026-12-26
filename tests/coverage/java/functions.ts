import fs from "node:fs";
import type { Case } from "./cases.ts";

export const functions: Case[] = [];
const pkg = "java.util.function.";
const apis = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
)
  .features.map((f: { name: string }) => f.name)
  .filter((api: string) => api.startsWith(pkg) && api.includes("(")) as string[];
const objects: Record<string, string> = {
  Consumer: "String",
  Predicate: "String",
  Supplier: "String",
  BiConsumer: "String,String",
  BiFunction: "String,String,String",
  Function: "String,String",
  UnaryOperator: "String",
  BiPredicate: "String,String"
};
for (const api of apis) {
  const name = api.slice(pkg.length).split(".")[0],
    method = api.slice(pkg.length + name.length + 1).split("(")[0];
  const owner = pkg + name;
  let setup = "",
    expression = "";
  const generics =
    objects[name] ??
    (name.startsWith("Obj") ||
    name.startsWith("To") ||
    (name.endsWith("Function") && !name.includes("To"))
      ? name.includes("Bi")
        ? "String,String"
        : "String"
      : "");
  const decl = owner + (generics ? "<" + generics + ">" : "");
  const prim =
    name.startsWith("Int") || name.startsWith("Double") || name.startsWith("Long");
  const double = name.startsWith("Double");
  const arg = double ? "4.5" : prim ? "4" : '"tree"';
  const bi =
    name.startsWith("Bi") ||
    name.includes("BiFunction") ||
    name.startsWith("Obj") ||
    name.includes("Binary");
  const args = bi ? arg + "," + (name.startsWith("Obj") || prim ? "3" : '"xy"') : arg;
  const params = bi ? "(x,y)" : "x";
  if (name.endsWith("Supplier")) {
    setup = `${decl} a=()->${name === "BooleanSupplier" ? "true" : name === "Supplier" ? '"pear"' : double ? "5.25" : "37"};`;
    expression = `a.${method}()`;
  } else if (name.endsWith("Consumer")) {
    const v = prim
      ? "(int)x"
      : name.startsWith("Obj")
        ? "x.length()+(int)y"
        : bi
          ? "x.length()+y.length()"
          : "x.length()";
    setup = `int[] seen=new int[]{0};${decl} a=${params}->{seen[0]=${v};};`;
    if (method === "andThen") {
      setup += `${decl} b=${params}->{seen[0]=seen[0]*3;};a.andThen(b).accept(${args});`;
    } else {
      setup += `a.accept(${args});`;
    }
    expression = "seen[0]";
  } else if (name.endsWith("Predicate")) {
    const test = prim ? "x>3" : bi ? "x.length()>y.length()" : "x.length()>3";
    setup = `${decl} a=${params}->${test};`;
    if (method === "test") {
      expression = `a.test(${args})`;
    } else if (method === "negate") {
      expression = `a.negate().test(${args})`;
    } else if (method === "isEqual") {
      expression = `${owner}.isEqual("tree").test("tree")`;
    } else if (method === "not") {
      expression = `${owner}.not(a).test(${args})`;
    } else {
      setup += `${decl} b=${params}->false;`;
      expression = `a.${method}(b).test(${args})`;
    }
  } else if (name === "BinaryOperator") {
    setup = `java.util.Comparator<String> c=(x,y)->x.length()-y.length();`;
    expression = `${owner}.${method}(c).apply("tree","xy")`;
  } else if (method === "identity") {
    expression = `${owner}.identity().apply${prim ? "As" + name.replace("UnaryOperator", "") : ""}(${arg})`;
  } else if (name.includes("UnaryOperator")) {
    const apply = "applyAs" + name.replace("UnaryOperator", "");
    setup = `${decl} a=x->x+2;${decl} b=x->x*3;`;
    expression =
      (method === apply ? `a.${apply}(${arg})` : `a.${method}(b).${apply}(${arg})`) +
      (double ? "+0.25" : "");
  } else if (name.includes("BinaryOperator")) {
    setup = `${decl} a=(x,y)->x*3-y;`;
    expression = `a.${method}(${args})`;
  } else if (name === "Function" || name === "BiFunction") {
    setup = `${decl} a=${params}->x+${bi ? "y" : '"a"'};`;
    if (method === "apply") {
      expression = `a.apply(${args})`;
    } else {
      setup += `${pkg}Function<String,String> b=x->x+"b";`;
      expression = `a.${method}(b).apply(${args})`;
    }
  } else {
    let expr = prim ? "x" : bi ? "x.length()+y.length()" : "x.length()";
    if (method === "apply") {
      expr = '"n="+(int)x';
    }
    if (method === "applyAsDouble") {
      expr += " + 0.25";
    }
    if (method === "applyAsInt" || method === "applyAsLong") {
      expr = "(int)(" + expr + ")";
    }
    setup = `${decl} a=${params}->${expr};`;
    expression = `a.${method}(${args})`;
  }
  functions.push({
    api,
    id: "function-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}
