import type { Case } from "./cases.ts";

// Every mutable operation receives its own buffer and backing storage. Include
// cursor state in observations to distinguish relative from absolute access.
export const buffers: Case[] = [];

function add(api: string, setup: string, expression: string) {
  buffers.push({
    api,
    section: "",
    id: `buffer-${api}`,
    batch: true,
    setup,
    expression
  });
}

for (const type of ["byte", "char", "short", "int", "float", "double"]) {
  const owner = `java.nio.${type[0].toUpperCase() + type.slice(1)}Buffer`;
  const scalar = (v: number) => (type === "int" ? `${v}` : `(${type})${v}`);
  const array = `new ${type}[]{${[11, 22, 33, 44, 55, 66].map(scalar).join(",")}}`;
  const storage = `${type}[] data=${array};`;
  const init = `${storage} var b=${owner}.wrap(data,1,4);`;
  const target = `${type}[] dst=new ${type}[4];`;
  const state = (name: string) =>
    `${name}.position()+"/"+${name}.limit()+"/"+${name}.capacity()`;
  const inspect = (name: string, indices: number[]) =>
    indices.map((i) => `(int)${name}[${i}]`).join('+"/"+');
  const changed = `b.position()+"/"+${inspect("data", [0, 1, 2, 3, 4, 5])}`;
  function check(signature: string, expression: string, extra = "", setup = init) {
    add(`${owner}.${signature}`, setup + extra, expression);
  }
  check(
    "allocate(int)",
    `${state("a")}+"/"+(int)a.get(3)`,
    `var a=${owner}.allocate(5);`,
    ""
  );
  check(
    `wrap(${type}[])`,
    `${state("a")}+"/"+(int)a.get(2)`,
    `var a=${owner}.wrap(data);data[2]=${scalar(77)};`,
    storage
  );
  check(`wrap(${type}[],int,int)`, state("b"));
  check("array()", `b.array()==data`);
  check("arrayOffset()", "b.slice().arrayOffset()");
  check("hasArray()", "b.hasArray() && !b.asReadOnlyBuffer().hasArray()");
  check("isDirect()", "b.isDirect()");
  check(
    "asReadOnlyBuffer()",
    `a.isReadOnly()+"/"+(int)a.get()+"/"+b.position()`,
    `var a=b.asReadOnlyBuffer();`
  );
  for (const [signature, call] of [
    ["position(int)", "position(3)"],
    ["limit(int)", "limit(3)"],
    ["flip()", "flip()"],
    ["clear()", "clear()"],
    ["rewind()", "rewind()"],
    ["reset()", "mark().position(4).reset()"],
    ["mark()", "position(3).mark().position(4).reset()"]
  ]) {
    check(signature, state("b"), `b.${call};`);
  }
  check(
    "compact()",
    `${state("b")}+"/"+${inspect("data", [0, 1, 2])}`,
    "b.position(2);b.compact();"
  );
  for (const [signature, call] of [
    ["slice()", "slice()"],
    ["slice(int,int)", "slice(2,2)"],
    ["duplicate()", "duplicate()"]
  ]) {
    check(
      signature,
      `${state("a")}+"/"+${changed}`,
      `var a=b.${call};a.put(${scalar(99)});`
    );
  }
  check("get()", `(int)b.get()+"/"+b.position()`);
  check("get(int)", `(int)b.get(3)+"/"+b.position()`);
  check(`put(${type})`, changed, `b.put(${scalar(91)});`);
  check(`put(int,${type})`, changed, `b.put(3,${scalar(92)});`);
  for (const absolute of [false, true]) {
    for (const part of [false, true]) {
      const signature = `${absolute ? "int," : ""}${type}[]${part ? ",int,int" : ""}`;
      const args = `${absolute ? "1," : ""}dst${part ? ",1,2" : ""}`;
      check(
        `get(${signature})`,
        `b.position()+"/"+${inspect("dst", [0, 1, 2, 3])}`,
        `${target} b.get(${args});`
      );
      check(
        `put(${signature})`,
        changed,
        `${target}dst[1]=${scalar(75)};dst[2]=${scalar(76)};b.put(${args});`
      );
    }
  }
  const other = `var a=${owner}.wrap(${array},2,2);`;
  check(`put(${owner})`, `${changed}+"/"+a.position()`, `${other}b.put(a);`);
  check(
    `put(int,${owner},int,int)`,
    `${changed}+"/"+a.position()`,
    `${other}b.put(2,a,0,2);`
  );
  check(`compareTo(${owner})`, `b.compareTo(a)`, other);
  check(
    `mismatch(${owner})`,
    `b.mismatch(a)`,
    `${other}a.position(1);a.put(3,${scalar(77)});`
  );
  check(
    "equals(java.lang.Object)",
    `b.equals(a) && !b.equals(a.position(2))`,
    `var a=b.slice();`
  );
  check("hashCode()", "b.hashCode()");
  if (type !== "char") {
    check("toString()", "b.toString()");
  }
}
