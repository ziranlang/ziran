import type { Case } from "./cases.ts";

export const builders: Case[] = [];
for (const type of ["StringBuilder", "StringBuffer"]) {
  const base = `${type} b=new ${type}("abcabc");`;
  function add(sig: string, expression: string, setup = base) {
    const api = `java.lang.${type}.${sig}`;
    builders.push({
      api,
      id: "builder-" + api,
      section: "",
      batch: true,
      setup,
      expression
    });
  }
  for (const [sig, arg] of [
    ["", ""],
    ["int", "3"],
    ["java.lang.String", '"ab"'],
    ["java.lang.CharSequence", 'new StringBuilder("pq")']
  ]) {
    add(
      `${type}(${sig})`,
      'b.append("xy").toString()+"/"+b.capacity()',
      `var b=new ${type}(${arg});`
    );
  }
  for (const [sig, arg, prep] of [
    ["char", "'A'"],
    ["boolean", "true"],
    ["int", "65"],
    ["long", "new java.util.concurrent.atomic.AtomicLong(-12345678).get()"],
    ["float", "2.5f"],
    ["double", "-4.0"],
    ["java.lang.String", '"快"'],
    ["java.lang.Object", "v", 'Object v="ok";'],
    ["java.lang.CharSequence", 'new StringBuilder("pq")'],
    ["java.lang.CharSequence,int,int", 'new StringBuilder("wxyz"),1,3'],
    ["char[]", "new char[]{'a','b','c'}"],
    ["char[],int,int", "new char[]{'a','b','c'},1,2"],
    ["java.lang.StringBuffer", 'new StringBuffer("pq")']
  ]) {
    add(`append(${sig})`, `b.append(${arg}).toString()`, base + (prep ?? ""));
    if (sig !== "java.lang.StringBuffer") {
      add(`insert(int,${sig})`, `b.insert(2,${arg}).toString()`, base + (prep ?? ""));
    }
  }
  for (const [sig, expr] of [
    ["appendCodePoint(int)", "appendCodePoint(128512)"],
    ["delete(int,int)", "delete(2,33)"],
    ["deleteCharAt(int)", "deleteCharAt(1)"],
    ["replace(int,int,java.lang.String)", 'replace(1,4,"new")'],
    ["repeat(int,int)", "repeat(9731,3)"],
    ["repeat(java.lang.CharSequence,int)", 'repeat("xy",3)'],
    ["reverse()", 'appendCodePoint(128512).append("z").reverse()']
  ]) {
    add(sig, `b.${expr}.toString()`);
  }
  for (const fn of ["indexOf", "lastIndexOf"]) {
    add(fn + "(java.lang.String)", `b.${fn}("bc")`);
    add(fn + "(java.lang.String,int)", `b.${fn}("bc",2)`);
  }
  add(`compareTo(java.lang.${type})`, `b.compareTo(new ${type}("abf"))`);
  add("toString()", 's+"/"+b.toString()', base + "String s=b.toString();b.append(42);");
  if (type === "StringBuffer") {
    for (const [sig, expr] of [
      ["length()", "length()"],
      ["capacity()", "capacity()"],
      ["charAt(int)", "charAt(1)+0"],
      ["codePointAt(int)", "codePointAt(6)"],
      ["codePointBefore(int)", "codePointBefore(8)"],
      ["codePointCount(int,int)", "codePointCount(2,9)"],
      ["offsetByCodePoints(int,int)", "offsetByCodePoints(9,-2)"],
      ["subSequence(int,int)", "subSequence(2,5).toString()"],
      ["substring(int)", "substring(1)"],
      ["substring(int,int)", "substring(1,5)"]
    ]) {
      add(sig, "b." + expr, base + 'b.appendCodePoint(128512).append("z");');
    }
    add("ensureCapacity(int)", "b.capacity()", base + "b.ensureCapacity(24);");
    add("trimToSize()", "b.capacity()", base + "b.trimToSize();");
    add("setCharAt(int,char)", "b.toString()", base + "b.setCharAt(2,'Z');");
    add(
      "setLength(int)",
      'b.length()+"/"+(b.charAt(5)+0)',
      base + "b.setLength(2);b.setLength(7);"
    );
    add(
      "getChars(int,int,char[],int)",
      '(a[1]+0)+"/"+(a[2]+0)',
      base + "char[] a={'x','y','z'};b.getChars(1,3,a,1);"
    );
  }
}
