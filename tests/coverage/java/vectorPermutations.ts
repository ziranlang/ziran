import type { Case } from "./cases.ts";

export const vectorPermutations: Case[] = [];
const p = "jdk.incubator.vector.",
  V = p + "Vector",
  M = V + "Mask",
  S = V + "Species",
  H = V + "Shuffle",
  O = V + "Operators.",
  A = p + "IntVector",
  idx = "new int[]{3,1,0,2}",
  mask = "new boolean[]{false,true,true,false}",
  init = `var s=${A}.SPECIES_128;`,
  m = `var m=${M}.fromArray(s,${mask},0);`,
  q = `var q=${H}.fromArray(s,${idx},0);`,
  setup = init + m + q;

function check(owner: string, sig: string, expression: string, pre = setup) {
  const api = owner + "." + sig;
  vectorPermutations.push({
    api,
    id: "vector-permute-" + api,
    section: "",
    batch: true,
    setup: pre,
    expression
  });
}

for (const [name, expr] of [
  ["allTrue()", "m.allTrue()"],
  ["anyTrue()", "m.anyTrue()"],
  ["trueCount()", "m.trueCount()"],
  ["firstTrue()", "m.firstTrue()"],
  ["lastTrue()", "m.lastTrue()"],
  ["not()", "m.not().toLong()"],
  ["compress()", "m.compress().toLong()"],
  ["vectorSpecies()", "m.vectorSpecies().vectorByteSize()"],
  ["toString()", "m.toString()"],
  ["toVector()", "m.toVector().toString()"],
  ["equals(java.lang.Object)", "m.equals(m.not().not())"],
  [`cast(${S})`, `m.cast(${p}FloatVector.SPECIES_128).toLong()`],
  [`check(${S})`, "m.check(s).toLong()"],
  [`fromLong(${S},long)`, `${M}.fromLong(s,29L).toLong()`],
  [`fromValues(${S},boolean[])`, `${M}.fromValues(s,${mask}).toLong()`]
]) {
  check(M, name, expr);
}
for (const op of ["and", "andNot", "eq", "or", "xor"]) {
  check(M, `${op}(${M})`, `m.${op}(${M}.fromLong(s,11L)).toLong()`);
}
check(
  M,
  "intoArray(boolean[],int)",
  'dst[1]+"/"+dst[2]+"/"+dst[3]',
  setup + "boolean[] dst=new boolean[6];m.intoArray(dst,1);"
);
for (const [sig, expr] of [
  [`fromArray(${S},int[],int)`, "q.toString()"],
  [`fromValues(${S},int[])`, `${H}.fromValues(s,${idx}).toString()`],
  [`iota(${S},int,int,boolean)`, `${H}.iota(s,2,1,false).toString()`],
  [`makeZip(${S},int)`, `${H}.makeZip(s,1).toString()`],
  [`makeUnzip(${S},int)`, `${H}.makeUnzip(s,0).toString()`],
  ["checkIndex(int)", "q.checkIndex(2)"],
  ["checkIndexes()", "q.checkIndexes().toString()"],
  ["wrapIndex(int)", "q.wrapIndex(-7)"],
  ["wrapIndexes()", `${H}.iota(s,3,1,false).wrapIndexes().toString()`],
  ["laneIsValid()", `${H}.iota(s,2,1,false).laneIsValid().toLong()`],
  ["laneSource(int)", "q.laneSource(2)"],
  ["length()", "q.length()"],
  ["toArray()", "q.toArray()[0]"],
  ["toString()", "q.toString()"],
  ["toVector()", "q.toVector().toString()"],
  ["vectorSpecies()", "q.vectorSpecies().elementSize()"],
  [`check(${S})`, "q.check(s).toString()"],
  [`cast(${S})`, `q.cast(${p}FloatVector.SPECIES_128).toString()`],
  [`rearrange(${H})`, "q.rearrange(q).toString()"],
  ["equals(java.lang.Object)", "q.equals(q.rearrange(q))"]
]) {
  check(H, sig, expr);
}
check(
  H,
  "intoArray(int[],int)",
  'dst[1]+"/"+dst[3]',
  setup + "int[] dst=new int[6];q.intoArray(dst,1);"
);
for (const [sig, expr] of [
  ["broadcast(long)", "s.broadcast(-5L)"],
  ["checkValue(long)", "s.checkValue(41L)"],
  ["equals(java.lang.Object)", `s.equals(${A}.SPECIES_256)`],
  ["fromArray(java.lang.Object,int)", `s.fromArray(${idx},0)`],
  ["iotaShuffle(int,int,boolean)", "s.iotaShuffle(3,2,true)"],
  ["loadMask(boolean[],int)", `s.loadMask(${mask},0)`],
  ["maskAll(boolean)", "s.maskAll(true)"],
  ["shuffleFromArray(int[],int)", `s.shuffleFromArray(${idx},0)`],
  ["shuffleFromValues(int[])", `s.shuffleFromValues(${idx})`],
  ["toString()", "s.toString()"],
  ["zero()", "s.zero()"]
]) {
  check(S, sig, expr);
}
for (const [t, l] of [
  ["int", ""],
  ["long", "L"]
]) {
  check(S, `loopBound(${t})`, `s.loopBound(17${l})`);
  for (const [owner, x] of [
    [S, "s"],
    [M, "m"]
  ]) {
    check(owner, `indexInRange(${t},${t})`, `${x}.indexInRange(3${l},5${l}).toLong()`);
  }
}
for (const [kind, bits] of [
  ["Byte", 64],
  ["Short", 64],
  ["Int", 128],
  ["Float", 128],
  ["Double", 256],
  ["Long", 256]
] as const) {
  const owner = p + kind + "Vector",
    type = kind.toLowerCase(),
    n = kind === "Byte" ? 8 : 4,
    arr = (v: number[]) =>
      `new ${type}[]{${v.map((x) => (type === "long" ? `${x}L` : `(${type})${x}`)).join(",")}}`,
    values = Array.from({ length: n }, (_, i) => (i + 2) % n),
    pre = `var s=${owner}.SPECIES_${bits};var a=${owner}.fromArray(s,${arr(values)},0);var b=a.add(${type === "long" ? "5L" : `(${type})5`});var m=a.lt(${type === "long" ? "2L" : `(${type})2`});var q=${H}.iota(s,1,1,true);`;
  function lanes(sig: string, call: string) {
    check(
      owner,
      sig,
      Array.from({ length: n }, (_, i) => `(int)v[${i}]`).join('+"/"+'),
      pre + `var v=${call}.toArray();`
    );
  }
  lanes(`rearrange(${H})`, "a.rearrange(q)");
  lanes(`rearrange(${H},${V})`, `a.rearrange(${H}.iota(s,2,1,false),b)`);
  lanes(`rearrange(${H},${M})`, "a.rearrange(q,m)");
  lanes(`selectFrom(${V})`, "a.selectFrom(b)");
  lanes(`selectFrom(${V},${M})`, "a.selectFrom(b,m)");
  check(owner, "toLongArray()", "(int)a.toLongArray()[1]", pre);
  if (kind === "Long") {
    continue;
  }
  lanes(`blend(long,${M})`, "a.blend(8L,m)");
  lanes(`broadcast(${S},long)`, `${owner}.broadcast(s,11L)`);
  lanes("broadcast(long)", "a.broadcast(6L)");
  for (const [ms, ma] of [
    ["", ""],
    ["," + M, ",m"]
  ]) {
    lanes(`lanewise(${O}Binary,long${ms})`, `a.lanewise(${O}ADD,3L${ma})`);
    check(
      owner,
      `compare(${O}Comparison,long${ms})`,
      `a.compare(${O}GE,2L${ma}).toLong()`,
      pre
    );
  }
}
const viaVector = setup + `var a=s.fromArray(${idx},0);var b=a.broadcast(3L);`;

function checkVector(sig: string, expr: string) {
  check(V, sig, expr, viaVector);
}

for (const op of [
  "abs",
  "neg",
  "bitSize",
  "byteSize",
  "elementSize",
  "length",
  "species",
  "toDoubleArray",
  "toIntArray",
  "toLongArray",
  "toShuffle",
  "toString"
]) {
  checkVector(`${op}()`, `a.${op}()` + (op.endsWith("Array") ? "[1]==1" : ""));
}
for (const op of ["min", "max", "lt", "eq"]) {
  checkVector(`${op}(${V})`, `a.${op}(b)`);
}
for (const [sig, expr] of [
  ["addIndex(int)", "a.addIndex(2)"],
  ["broadcast(long)", "a.broadcast(4L)"],
  ["maskAll(boolean)", "a.maskAll(false)"],
  ["equals(java.lang.Object)", "a.equals(b)"],
  [`check(${S})`, "a.check(s)"],
  [`blend(${V},${M})`, "a.blend(b,m)"],
  [`blend(long,${M})`, "a.blend(6L,m)"],
  [`compress(${M})`, "a.compress(m)"],
  [`expand(${M})`, "a.expand(m)"],
  ["slice(int)", "a.slice(2)"],
  ["unslice(int)", "a.unslice(1)"],
  [`rearrange(${H},${V})`, `a.rearrange(${H}.iota(s,1,1,false),b)`]
]) {
  checkVector(sig, expr);
}
for (const [ms, ma] of [
  ["", ""],
  ["," + M, ",m"]
]) {
  for (const op of ["add", "sub", "mul", "div", "selectFrom"]) {
    checkVector(`${op}(${V}${ms})`, `a.${op}(b${ma})`);
  }
  for (const [sig, expr] of [
    [`rearrange(${H}`, "a.rearrange(q"],
    [`slice(int,${V}`, "a.slice(2,b"],
    [`unslice(int,${V},int`, "a.unslice(2,b,1"],
    [`test(${O}Test`, `a.test(${O}IS_DEFAULT`],
    [`lanewise(${O}Unary`, `a.lanewise(${O}NEG`],
    [`lanewise(${O}Ternary,${V},${V}`, `a.lanewise(${O}BITWISE_BLEND,b,b`],
    [`reduceLanesToLong(${O}Associative`, `a.reduceLanesToLong(${O}ADD`]
  ]) {
    checkVector(sig + ms + ")", expr + ma + ")");
  }
  for (const [t, x] of [
    [V, "b"],
    ["long", "2L"]
  ]) {
    checkVector(`compare(${O}Comparison,${t}${ms})`, `a.compare(${O}GT,${x}${ma})`);
    checkVector(`lanewise(${O}Binary,${t}${ms})`, `a.lanewise(${O}XOR,${x}${ma})`);
  }
}
