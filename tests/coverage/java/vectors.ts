import type { Case } from "./cases.ts";

export const vectors: Case[] = [];
const pkg = "jdk.incubator.vector.";
const vector = pkg + "Vector",
  mask = pkg + "VectorMask",
  species = pkg + "VectorSpecies",
  op = pkg + "VectorOperators.";
for (const [type, width] of [
  ["byte", 8],
  ["short", 16],
  ["int", 32],
  ["float", 32],
  ["double", 64],
  ["long", 64]
] as const) {
  const owner = pkg + type[0].toUpperCase() + type.slice(1) + "Vector";
  const scalar = (n: number) =>
    type === "long" ? `${n}L` : type === "int" ? `${n}` : `(${type})${n}`;
  const fixed = (bits: number) => owner + ".SPECIES_" + bits;
  const init = `var s=${fixed(width * 8)};`;
  const array = (values: number[]) => `new ${type}[]{${values.map(scalar).join(",")}}`;
  const data = array([type === "long" ? 4294967302 : 6, -3, 8, 0, -8, 9, 10, 2]);
  const other = array([2, -1, 4, 1, 2, 3, -2, 1]);
  const a = `var a=${owner}.fromArray(s,${data},0);`;
  const b = `var b=${owner}.fromArray(s,${other},0);`;
  const m = `var m=${mask}.fromArray(s,new boolean[]{false,true,false,true,true,false,false,true},0);`;
  const setup = init + a + b + m;
  const observe = (item: string) =>
    Array.from(
      { length: 8 },
      (_, i) => `${type === "long" ? "" : "(int)"}${item.replace("#", String(i))}`
    ).join('+"/"+');
  function add(signature: string, expr: string, pre = setup) {
    const api = owner + "." + signature;
    vectors.push({
      id: `vector-${api}`,
      api,
      batch: true,
      section: "",
      expression: expr,
      setup: pre
    });
  }
  function lanes(sig: string, call: string, pre = setup) {
    add(sig, observe("v.lane(#)"), pre + `var v=${call};`);
  }
  for (const bits of [64, 128, 256, 512]) {
    add(
      "SPECIES_" + bits,
      's.length()+"/"+s.vectorBitSize()+"/"+s.elementSize()',
      `var s=${fixed(bits)};`
    );
  }
  lanes(`zero(${species})`, `${owner}.zero(s)`, init);
  lanes(`broadcast(${species},${type})`, `${owner}.broadcast(s,${scalar(-3)})`, init);
  lanes(`broadcast(${type})`, `a.broadcast(${scalar(9)})`);
  add("lane(int)", '(int)a.lane(1)+"/"+(int)a.lane(6)');
  lanes(`withLane(int,${type})`, `a.withLane(3,${scalar(13)})`);
  lanes("addIndex(int)", "a.addIndex(2)");
  for (const name of [
    "abs",
    "neg",
    ...(width < 32 || type === "int" || type === "long" ? ["not"] : [])
  ]) {
    lanes(name + "()", `a.${name}()`);
  }
  for (const [param, value] of [
    [type, scalar(2)],
    [vector, "b"]
  ]) {
    for (const fn of [
      "add",
      "sub",
      "mul",
      "div",
      "min",
      "max",
      ...(["byte", "short", "int", "long"].includes(type) ? ["and", "or"] : [])
    ]) {
      lanes(`${fn}(${param})`, `a.${fn}(${value})`);
      if (["add", "sub", "mul", "div"].includes(fn)) {
        lanes(`${fn}(${param},${mask})`, `a.${fn}(${value},m)`);
      }
    }
    lanes(`blend(${param},${mask})`, `a.blend(${value},m)`);
    for (const fn of ["eq", "lt"]) {
      add(`${fn}(${param})`, `a.${fn}(${value}).toLong()`);
    }
    for (const masked of [false, true]) {
      const ms = masked ? "," + mask : "",
        ma = masked ? ",m" : "";
      if (!masked || param !== vector) {
        add(
          `compare(${op}Comparison,${param}${ms})`,
          `a.compare(${op}GE,${value}${ma}).toLong()`
        );
      }
      lanes(
        `lanewise(${op}Binary,${param}${ms})`,
        `a.lanewise(${op}ADD,${value}${ma})`
      );
      if (["byte", "short", "int", "long"].includes(type)) {
        for (const [p2, v2] of [
          [type, scalar(3)],
          [vector, "b"]
        ]) {
          lanes(
            `lanewise(${op}Ternary,${param},${p2}${ms})`,
            `a.lanewise(${op}BITWISE_BLEND,${value},${v2}${ma})`
          );
          if (!masked) {
            lanes(`bitwiseBlend(${param},${p2})`, `a.bitwiseBlend(${value},${v2})`);
          }
        }
      }
    }
  }
  for (const masked of [false, true]) {
    const ms = masked ? "," + mask : "",
      ma = masked ? ",m" : "";
    lanes(`lanewise(${op}Unary${ms})`, `a.lanewise(${op}NEG${ma})`);
    add(`test(${op}Test${ms})`, `a.test(${op}IS_NEGATIVE${ma}).toLong()`);
    for (const fn of ["reduceLanes", "reduceLanesToLong"]) {
      add(`${fn}(${op}Associative${ms})`, `(int)a.${fn}(${op}ADD${ma})`);
    }
    for (const indexed of [false, true]) {
      const idx = indexed ? ",int[],int" : "",
        args = indexed ? ",new int[]{7,6,5,4,3,2,1,0},0" : "";
      lanes(
        `fromArray(${species},${type}[],int${idx}${ms})`,
        `${owner}.fromArray(s,${data},0${args}${ma})`,
        init + m
      );
      add(
        `intoArray(${type}[],int${idx}${ms})`,
        observe("dst[#]"),
        setup + `${type}[] dst=${other};a.intoArray(dst,0${args}${ma});`
      );
    }
  }
  for (const method of ["compress", "expand"]) {
    lanes(`${method}(${mask})`, `a.${method}(m)`);
  }
  lanes("slice(int)", "a.slice(3)");
  lanes(`slice(int,${vector})`, "a.slice(3,b)");
  lanes(`slice(int,${vector},${mask})`, "a.slice(3,b,m)");
  lanes("unslice(int)", "a.unslice(3)");
  lanes(`unslice(int,${vector},int)`, "a.unslice(3,b,1)");
  lanes(`unslice(int,${vector},int,${mask})`, "a.unslice(3,b,0,m)");
  add("equals(java.lang.Object)", 'a.equals(b)+"/"+a.equals(a.withLane(0,a.lane(0)))');
  for (const method of ["toArray", "toDoubleArray", "toIntArray"]) {
    add(
      method + "()",
      type === "long" && method === "toDoubleArray"
        ? Array.from({ length: 8 }, (_, i) => `(dst[${i}]==a.lane(${i}))`).join('+"/"+')
        : observe("dst[#]"),
      (type === "long" && method === "toIntArray"
        ? setup.replace("4294967302L", "6L")
        : setup) + `var dst=a.${method}();`
    );
  }
  if (["byte", "short", "int", "long"].includes(type)) {
    add("toString()", "a.toString()");
  }
}
