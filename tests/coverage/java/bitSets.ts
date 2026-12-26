import type { Case } from "./cases.ts";

export const bitSets: Case[] = [];
const type = "java.util.BitSet",
  empty = `var a=new ${type}();`,
  seed = empty + "a.set(0);a.set(30,35);a.set(66);",
  other = `var b=new ${type}();b.set(32,38);b.set(101);`;

function check(signature: string, expression: string, extra = "", start = seed) {
  const api = type + "." + signature;
  bitSets.push({
    api,
    id: "bits-" + api,
    section: "",
    batch: true,
    setup: start + extra,
    expression
  });
}

check("BitSet()", "a.size()", "", empty);
check("BitSet(int)", "a.size()", "", `var a=new ${type}(137);`);
for (const method of [
  "size",
  "isEmpty",
  "toString",
  "cardinality",
  "length",
  "hashCode"
]) {
  check(method + "()", `a.${method}()`);
}
for (const [sig, args] of [
  ["set(int)", "121"],
  ["set(int,boolean)", "32,false"],
  ["set(int,int)", "60,68"],
  ["set(int,int,boolean)", "0,33,false"],
  ["flip(int)", "31"],
  ["flip(int,int)", "29,38"],
  ["clear()", ""],
  ["clear(int)", "0"],
  ["clear(int,int)", "31,66"]
]) {
  check(sig, "a.toString()", `a.${sig.split("(")[0]}(${args});`);
}
for (const method of [
  "nextSetBit",
  "nextClearBit",
  "previousSetBit",
  "previousClearBit"
]) {
  check(method + "(int)", `a.${method}(32)+"/"+a.${method}(59)+"/"+a.${method}(125)`);
}
check("get(int)", "a.get(33) && !a.get(59)");
check("get(int,int)", "a.get(29,99).toString()");
for (const op of ["and", "andNot", "or", "xor"]) {
  check(`${op}(${type})`, 'a.toString()+"/"+b.cardinality()', other + `a.${op}(b);`);
}
check(`intersects(${type})`, "a.intersects(b)", other);
check("equals(java.lang.Object)", "a.equals(b)", other + "b.clear();b.or(a);");
check("clone()", "b.toString()", "var b=a.clone();a.clear();");
check("stream()", "a.stream().sum()");
check(
  "toByteArray()",
  'bytes.length+"/"+bytes[3]+"/"+bytes[4]+"/"+bytes[8]',
  "var bytes=a.toByteArray();"
);
const bytes = "byte[] data=new byte[]{(byte)7,(byte)-122,(byte)0,(byte)65,(byte)0};";
check("valueOf(byte[])", `${type}.valueOf(data).toString()`, "", bytes);
check(
  "valueOf(java.nio.ByteBuffer)",
  `${type}.valueOf(b).toString()+"/"+b.position()`,
  "var b=java.nio.ByteBuffer.wrap(data,1,3);",
  bytes
);
