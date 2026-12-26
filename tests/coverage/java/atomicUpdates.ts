import type { Case } from "./cases.ts";

export const atomicUpdates: Case[] = [];
const pkg = "java.util.concurrent.atomic.",
  fn = "java.util.function.";

function check(k: string, sig: string, setup: string, expression: string) {
  const api = pkg + k + "." + sig;
  atomicUpdates.push({
    api,
    id: "atomic-update-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

for (const [type, primitive, op] of [
  ["Integer", "int", "Int"],
  ["Long", "long", "Long"],
  ["Reference", "java.lang.Object", ""]
]) {
  for (const indexed of [false, true]) {
    const owner = "Atomic" + type + (indexed ? "Array" : ""),
      ref = op === "",
      ctor = `new ${pkg + owner}${ref ? "<String>" : ""}`,
      x = ref ? '"oak"' : "8",
      y = ref ? '"tail"' : "3",
      init = indexed ? `var a=${ctor}(3);a.set(1,${x});` : `var a=${ctor}(${x});`;
    for (const [method, binary] of [
      ["getAndUpdate", false],
      ["updateAndGet", false],
      ["getAndAccumulate", true],
      ["accumulateAndGet", true]
    ] as const) {
      const operator = fn + op + (binary ? "Binary" : "Unary") + "Operator",
        decl = operator + (ref ? "<String>" : ""),
        lambda = ref
          ? binary
            ? '(x,y)->x+"/"+y'
            : 'x->x+"!"'
          : binary
            ? "(x,y)->x*3-y"
            : "x->x*2+1";
      check(
        owner,
        `${method}(${indexed ? "int," : ""}${binary ? primitive + "," : ""}${operator})`,
        init +
          `${decl} f=${lambda};var old=a.${method}(${indexed ? "1," : ""}${binary ? y + "," : ""}f);`,
        `old+"/"+a.get(${indexed ? "1" : ""})`
      );
    }
  }
}
for (const kind of ["Long", "Double"]) {
  const owner = kind + "Accumulator",
    t = kind.toLowerCase(),
    operator = fn + kind + "BinaryOperator",
    setup = `${operator} f=(x,y)->x*y;var a=new ${pkg + owner}(f,1);`,
    used = setup + `a.accumulate(3);a.accumulate(${kind === "Double" ? "2.5" : "5"});`;
  check(owner, `${owner}(${operator},${t})`, setup, "(int)a.get()");
  check(owner, `accumulate(${t})`, used, "(int)(a.get()*2)");
  check(owner, "getThenReset()", used, '(int)a.getThenReset()+"/"+(int)a.get()');
  check(owner, "reset()", used + "a.reset();", "(int)a.get()");
  for (const method of [
    "get",
    "intValue",
    "longValue",
    "doubleValue",
    "floatValue",
    "toString"
  ]) {
    check(
      owner,
      `${method}()`,
      used,
      method === "toString" ? "a.toString()" : `(int)(a.${method}()*2)`
    );
  }
}
