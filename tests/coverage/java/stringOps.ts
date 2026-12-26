import type { Case } from "./cases.ts";

export const stringOps: Case[] = [];
const str = "java.lang.String",
  seq = "java.lang.CharSequence",
  obj = "java.lang.Object",
  init = 'String s="ab🌱ab";';

function check(sig: string, expression: string, setup = init, owner = str) {
  const api = owner + "." + sig;
  if (
    sig === "getBytes(java.lang.String)" ||
    (sig.startsWith("String(byte[]") && sig.endsWith("java.lang.String)"))
  ) {
    setup = `int result=0;try{${setup}result=${expression};}catch(Exception e){throw new RuntimeException("unexpected encoding failure");}`;
    expression = "result";
  }
  stringOps.push({
    api,
    id: "utf16-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

function ch(sig: string, args: string, setup = "", cast = "") {
  check(
    sig,
    `${cast}Character.${sig.split("(")[0]}(${args})`,
    setup,
    "java.lang.Character"
  );
}

const pair = "char[] u=new char[]{(char)65,(char)55356,(char)57137,(char)66};";
for (const [method, args] of [
  ["codePointAt", "1"],
  ["codePointBefore", "3"]
]) {
  ch(`${method}(${seq},int)`, `"A🌱B",${args}`);
  ch(`${method}(char[],int)`, `u,${args}`, pair);
  ch(`${method}(char[],int,int)`, `u,${args},2`, pair);
}
ch("codePointCount(char[],int,int)", "u,1,3", pair);
ch(`codePointCount(${seq},int,int)`, '"A🌱B",1,4');
ch("offsetByCodePoints(char[],int,int,int,int)", "u,0,4,4,-2", pair);
ch(`offsetByCodePoints(${seq},int,int)`, '"A🌱B",1,2');
for (const [op, v] of [
  ["isBmpCodePoint", "65535"],
  ["isValidCodePoint", "1114112"],
  ["isSupplementaryCodePoint", "128512"],
  ["charCount", "128512"],
  ["lowSurrogate", "127793"],
  ["highSurrogate", "127793"]
]) {
  ch(op + "(int)", v, "", op.endsWith("Surrogate") ? "(int)" : "");
}
for (const [op, n] of [
  ["isLowSurrogate", "57137"],
  ["isHighSurrogate", "55356"],
  ["isSurrogate", "55357"],
  ["isSpace", "12"]
]) {
  ch(op + "(char)", `(char)${n}`);
}
for (const [op, n] of [
  ["isISOControl", "159"],
  ["isSpaceChar", "160"],
  ["isWhitespace", "8199"]
]) {
  for (const t of ["char", "int"]) {
    ch(op + `(${t})`, `(${t})${n}`);
  }
}
for (const op of ["isSurrogatePair", "toCodePoint"]) {
  ch(op + "(char,char)", "(char)55356,(char)57137");
}
ch("forDigit(int,int)", "14,16", "", "(int)");
check(
  "toChars(int)",
  '(int)u[0]+"/"+(int)u[1]',
  "var u=Character.toChars(127793);",
  "java.lang.Character"
);
check(
  "toChars(int,char[],int)",
  'n+"/"+(int)u[1]+"/"+(int)u[2]',
  "char[] u=new char[4];int n=Character.toChars(127793,u,1);",
  "java.lang.Character"
);
for (const [sig, expr] of [
  ["codePointAt(int)", "s.codePointAt(2)"],
  ["codePointBefore(int)", "s.codePointBefore(4)"],
  ["codePointCount(int,int)", "s.codePointCount(1,5)"],
  ["offsetByCodePoints(int,int)", "s.offsetByCodePoints(4,-2)"],
  ["isEmpty()", "s.isEmpty()"],
  ["hashCode()", "s.hashCode()"],
  [`compareTo(${str})`, 's.compareTo("ac")'],
  [`compareToIgnoreCase(${str})`, 's.compareToIgnoreCase("AC")'],
  [`equals(${obj})`, 's.equals("ab🌱ab")'],
  [`equalsIgnoreCase(${str})`, 's.equalsIgnoreCase("AB🌱AB")'],
  [`contains(${seq})`, 's.contains("🌱a")'],
  [`contentEquals(${seq})`, "s.contentEquals(new StringBuilder(s))"],
  ["contentEquals(java.lang.StringBuffer)", "s.contentEquals(new StringBuffer(s))"],
  ["indexOf(int)", "s.indexOf(127793)"],
  ["indexOf(int,int)", "s.indexOf(97,1)"],
  ["indexOf(int,int,int)", "s.indexOf(97,1,4)"],
  [`indexOf(${str},int,int)`, 's.indexOf("ab",1,6)'],
  ["lastIndexOf(int)", "s.lastIndexOf(97)"],
  ["lastIndexOf(int,int)", "s.lastIndexOf(98,4)"],
  ["replace(char,char)", "s.replace('a','!')"],
  [`replace(${seq},${seq})`, 's.replace("ab","xyz")'],
  [`regionMatches(int,${str},int,int)`, 's.regionMatches(2,"🌱aa",0,3)'],
  [`regionMatches(boolean,int,${str},int,int)`, 's.regionMatches(true,4,"-AB",1,2)'],
  ["toCharArray()", "(int)s.toCharArray()[3]"],
  ["toLowerCase()", '"HELLO".toLowerCase()'],
  ["toUpperCase()", "s.toUpperCase()"],
  ["intern()", 's.intern()=="ab🌱ab"'],
  ["chars()", "s.chars().sum()"],
  ["codePoints()", "s.codePoints().sum()"],
  ["lines()", '"a\\rb\\r\\nc\\n".lines().count()'],
  ["getBytes()", "s.getBytes().length"],
  [`getBytes(${str})`, 's.getBytes("UTF-8")[2]']
]) {
  check(sig, expr);
}
for (const op of ["isBlank", "strip", "stripLeading", "stripTrailing", "trim"]) {
  check(op + "()", `" 　x　 ".${op}()`);
}
check("indent(int)", '" x\\n  y".indent(-1).hashCode()');
check("stripIndent()", '"  x\\n   y".stripIndent().hashCode()');
check("translateEscapes()", '"a\\\\s\\\\141".translateEscapes()');
check(
  "getChars(int,int,char[],int)",
  '(int)d[1]+"/"+(int)d[2]',
  init + "char[] d=new char[4];s.getChars(2,4,d,1);"
);
check(
  "getBytes(int,int,byte[],int)",
  'd[1]+"/"+d[2]',
  init + "byte[] d=new byte[4];s.getBytes(2,4,d,1);"
);
check(
  "transform(java.util.function.Function)",
  "s.transform(f)",
  init + 'java.util.function.Function<String,String> f=v->v+"!";'
);
for (const [t, arg] of [
  ["boolean", "false"],
  ["char", "'z'"],
  ["int", "-62"],
  ["float", "2.5f"],
  ["double", "-3.125"],
  [obj, 'new StringBuilder("ok")']
]) {
  check(`valueOf(${t})`, `String.valueOf(${arg})`, "");
}
for (const name of ["valueOf", "copyValueOf", "String"]) {
  for (const part of [false, true]) {
    check(
      `${name}(char[]${part ? ",int,int" : ""})`,
      `${name === "String" ? "new String" : "String." + name}(u${part ? ",1,2" : ""})`,
      pair
    );
  }
}
const bytes = "byte[] a=new byte[]{(byte)65,(byte)-61,(byte)-87,(byte)66};";
for (const [sig, args] of [
  ["", ""],
  [",int", ",1"],
  [",int,int", ",1,2"],
  [",int,int,int", ",2,1,2"],
  [`,${str}`, ',"UTF-8"'],
  [`,int,int,${str}`, ',1,2,"UTF-8"']
]) {
  check(`String(byte[]${sig})`, `new String(a${args}).hashCode()`, bytes);
}
check("String()", "new String().length()", "");
check(`String(${str})`, "new String(s)");
for (const type of ["StringBuffer", "StringBuilder"]) {
  check(`String(java.lang.${type})`, `new String(new ${type}(s))`);
}
check("String(int[],int,int)", "new String(new int[]{65,127793,66},1,2)", "");
check(`join(${seq},${seq}[])`, 'String.join("-","a","b","c")', "");
check(
  `join(${seq},java.lang.Iterable)`,
  'String.join("-",a)',
  'var a=new java.util.ArrayList<String>();a.add("fig");a.add("lime");'
);
for (const [sig, expr] of [
  ["chars()", "a.chars().sum()"],
  ["codePoints()", "a.codePoints().sum()"],
  ["isEmpty()", "a.isEmpty()"],
  [`compare(${seq},${seq})`, 'CharSequence.compare(a,"ad")']
]) {
  check(sig, expr, 'CharSequence a="ab🌱";', seq);
}
