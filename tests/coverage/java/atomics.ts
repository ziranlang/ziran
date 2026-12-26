import type { Case } from "./cases.ts";

export const atomics: Case[] = [];
const pkg = "java.util.concurrent.atomic.";

function add(owner: string, signature: string, setup: string, expression: string) {
  const api = pkg + owner + "." + signature;
  atomics.push({
    id: "atomic-" + api,
    api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

for (const base of ["Boolean", "Integer", "Long", "Reference"]) {
  for (const indexed of [false, true]) {
    if (indexed && base === "Boolean") {
      continue;
    }
    const ref = base === "Reference",
      bool = base === "Boolean";
    const owner = "Atomic" + base + (indexed ? "Array" : "");
    const scalar = ref
      ? "java.lang.Object"
      : bool
        ? "boolean"
        : base === "Long"
          ? "long"
          : "int";
    const create = `new ${pkg + owner}${ref ? "<String>" : ""}`;
    const [old, next, third] = ref
      ? ['"oak"', '"ash"', '"fir"']
      : bool
        ? ["true", "false", "true"]
        : ["17", "-8", "41"];
    const idx = indexed ? "1" : "",
      prefix = indexed ? "1," : "",
      param = indexed ? "int," : "";
    const read = `a.get(${idx})`;
    const init = indexed
      ? `var a=${create}(3);a.set(1,${old});`
      : `var a=${create}(${old});`;
    function check(sig: string, expression: string, action = "", start = init) {
      add(owner, sig, start + action, expression);
    }
    check(
      owner + "(" + (indexed ? "int" : "") + ")",
      indexed ? 'a.length()+"/"+a.get(2)' : '"v="+a.get()',
      "",
      `var a=${create}(${indexed ? "3" : ""});`
    );
    if (!indexed) {
      check(owner + "(" + scalar + ")", read);
    } else {
      check("length()", "a.length()");
      if (base !== "Long") {
        check(
          owner + "(" + scalar + "[])",
          read,
          "",
          `var b=new ${ref ? "String" : "int"}[]{${third},${old}};var a=${create}(b);b[1]=${next};`
        );
      }
    }
    for (const f of ["get", "getPlain", "getOpaque", "getAcquire"]) {
      check(`${f}(${indexed ? "int" : ""})`, `a.${f}(${idx})`);
    }
    for (const f of ["set", "setPlain", "setOpaque", "setRelease", "lazySet"]) {
      check(`${f}(${param + scalar})`, read, `a.${f}(${prefix + next});`);
    }
    check(`getAndSet(${param + scalar})`, `a.getAndSet(${prefix + next})+"/"+${read}`);
    for (const f of [
      "compareAndSet",
      "compareAndExchange",
      "compareAndExchangeAcquire",
      "compareAndExchangeRelease",
      "weakCompareAndSet",
      "weakCompareAndSetPlain",
      "weakCompareAndSetAcquire",
      "weakCompareAndSetRelease",
      "weakCompareAndSetVolatile"
    ]) {
      const call = `a.${f}(${prefix}`;
      const action = `var miss=${call + next},${third});var hit=${call + old},${next});`;
      check(`${f}(${param + scalar},${scalar})`, `miss+"/"+hit+"/"+${read}`, action);
    }
    check("toString()", "a.toString()");
    if (ref || bool) {
      continue;
    }
    for (const f of [
      "getAndIncrement",
      "getAndDecrement",
      "incrementAndGet",
      "decrementAndGet"
    ]) {
      check(`${f}(${indexed ? "int" : ""})`, `a.${f}(${idx})+"/"+${read}`);
    }
    for (const f of ["getAndAdd", "addAndGet"]) {
      check(
        `${f}(${param + scalar})`,
        `a.${f}(${prefix}23)+"/"+${read}`,
        `a.set(${prefix}2147483640);`
      );
    }
    if (!indexed) {
      for (const f of ["intValue", "longValue", "doubleValue", "floatValue"]) {
        check(f + "()", `(int)a.${f}()`);
      }
    }
  }
}
for (const marked of [false, true]) {
  const kind = marked ? "Mark" : "Stamp",
    owner = marked ? "AtomicMarkableReference" : "AtomicStampedReference",
    type = marked ? "boolean" : "int",
    old = marked ? "true" : "7",
    next = marked ? "false" : "11";
  const init = `var a=new ${pkg + owner}<String>("oak",${old});`;
  const flag = marked ? "a.isMarked()" : "a.getStamp()";
  const state = `a.getReference()+"/"+${flag}`;
  const check = (s: string, e: string, action = "") => add(owner, s, init + action, e);
  check(owner + `(java.lang.Object,${type})`, state);
  check("getReference()", "a.getReference()");
  check(flag.slice(2), flag);
  check(`get(${type}[])`, 'a.get(b)+"/"+b[0]', `var b=new ${type}[1];`);
  check(`set(java.lang.Object,${type})`, state, `a.set("ash",${next});`);
  check(
    `attempt${kind}(java.lang.Object,${type})`,
    `a.attempt${kind}("oak",${next})+"/"+${state}`
  );
  for (const f of ["compareAndSet", "weakCompareAndSet"]) {
    check(
      `${f}(java.lang.Object,java.lang.Object,${type},${type})`,
      `miss+"/"+hit+"/"+${state}`,
      `var miss=a.${f}("oak","ash",${next},${old});var hit=a.${f}("oak","ash",${old},${next});`
    );
  }
}
for (const owner of ["LongAdder", "DoubleAdder"]) {
  const init = `var a=new ${pkg + owner}();`;
  const start = init + "a.add(23);a.add(-7);";
  add(owner, owner + "()", init, "(int)a.sum()");
  add(
    owner,
    owner === "LongAdder" ? "add(long)" : "add(double)",
    start,
    "(int)a.sum()"
  );
  for (const f of ["sum", "longValue", "doubleValue", "floatValue", "intValue"]) {
    add(owner, f + "()", start, `(int)a.${f}()`);
  }
  add(owner, "reset()", start + "a.reset();", "(int)a.sum()");
  add(owner, "sumThenReset()", start, '(int)a.sumThenReset()+"/"+(int)a.sum()');
  add(
    owner,
    "toString()",
    owner === "LongAdder" ? start : init + "a.add(12.5);",
    "a.toString()"
  );
  if (owner === "LongAdder") {
    for (const f of ["increment", "decrement"]) {
      add(owner, f + "()", start + `a.${f}();`, "a.sum()");
    }
  }
}
