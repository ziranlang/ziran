import fs from "node:fs";
import type { Case } from "./cases.ts";

export const outputs: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.io.",
  byteSink = "new java.io.ByteArrayOutputStream()",
  charSink = "new java.io.StringWriter()";
const existing = new Set([
  "ByteArrayOutputStream.ByteArrayOutputStream()",
  "ByteArrayOutputStream.write(int)",
  "ByteArrayOutputStream.size()",
  "ByteArrayOutputStream.toByteArray()",
  "PrintStream.PrintStream(java.io.OutputStream)",
  "PrintStream.println(int)",
  "PrintStream.println(boolean)",
  "PrintStream.println(java.lang.String)"
]);

function probe(api: string, setup: string, expression: string) {
  if (!existing.has(api) && inventory.has(pkg + api)) {
    outputs.push({
      api: pkg + api,
      id: "outputs-" + api,
      section: "",
      batch: true,
      setup: `String result="";try{${setup}result=""+(${expression});}catch(Exception ex){throw new RuntimeException("unexpected I/O failure");}`,
      expression: "result"
    });
  }
}

for (const name of [
  "ByteArrayOutputStream",
  "OutputStream",
  "BufferedOutputStream",
  "FilterOutputStream",
  "DataOutputStream",
  "DataOutput",
  "StringWriter",
  "Writer",
  "BufferedWriter",
  "CharArrayWriter",
  "PrintWriter",
  "PrintStream"
]) {
  const chars = name.endsWith("Writer"),
    unit = chars ? "char" : "byte",
    stream = chars ? "java.io.Writer" : "java.io.OutputStream",
    sink = chars ? charSink : byteSink,
    concrete =
      (
        {
          Writer: "StringWriter",
          OutputStream: "ByteArrayOutputStream",
          DataOutput: "DataOutputStream"
        } as Record<string, string>
      )[name] ?? name;
  const decl = name === concrete ? "var" : pkg + name;
  const memory = ["ByteArrayOutputStream", "CharArrayWriter", "StringWriter"].includes(
      concrete
    ),
    print = concrete.startsWith("Print"),
    buffer = concrete.startsWith("Buffered");
  const init = `var dst=${memory ? "new java.io." + concrete + "(2)" : sink};${decl} a=${memory ? "dst" : `new java.io.${concrete}(dst${buffer ? ",4" : ""})`};`;
  const flush = name === "DataOutput" ? "" : "a.flush();";
  const observe = chars
    ? 'dst.toString().length()+"/"+(dst.toString().charAt(0)+0)+"/"+(dst.toString().charAt(dst.toString().length()-1)+0)'
    : 'dst.size()+"/"+dst.toByteArray()[0]+"/"+dst.toByteArray()[dst.size()-1]';
  function add(sig: string, op: string, expression = observe, setup = init) {
    probe(`${name}.${sig}`, setup + op, expression);
  }
  function write(sig: string, op: string) {
    add(sig, op + flush);
  }
  if (concrete === name) {
    if (memory) {
      for (const arg of ["", "2"]) {
        add(
          `${name}(${arg ? "int" : ""})`,
          "a.write(65);",
          observe,
          `var dst=new java.io.${name}(${arg});var a=dst;`
        );
      }
    } else {
      for (const arg of ["", ...(buffer ? [",4"] : print ? [",true"] : [])]) {
        add(
          `${name}(${stream}${arg === ",4" ? ",int" : arg ? ",boolean" : ""})`,
          "a.write(65);a.flush();",
          observe,
          `var dst=${sink};var a=new java.io.${name}(dst${arg});`
        );
      }
    }
  }
  write("write(int)", "a.write(321);");
  for (const part of [false, true]) {
    write(
      `write(${unit}[]${part ? ",int,int" : ""})`,
      `a.write(new ${unit}[]{65,66,67,68}${part ? ",1,2" : ""});`
    );
  }
  if (chars) {
    write("write(java.lang.String)", 'a.write("AB树");');
    write("write(java.lang.String,int,int)", 'a.write("a树bc",1,2);');
  } else {
    write("writeBytes(byte[])", "a.writeBytes(new byte[]{1,2,-1});");
  }
  add("flush()", "a.write(72);a.flush();");
  add("close()", "a.write(71);a.close();");
  add("reset()", "a.write(33);a.reset();a.write(46);");
  add("size()", "a.write(1);a.write(2);", "a.size()");
  add("toString()", "a.write(97);a.write(98);", "a.toString()");
  add("toCharArray()", "a.write(97);var v=a.toCharArray();v[0]=100;", "a.toString()");
  add("getBuffer()", 'a.write(97);a.getBuffer().append("b");', "a.toString()");
  add("newLine()", "a.write(88);a.newLine();a.flush();");
  add(
    `writeTo(${stream})`,
    `a.write(65);a.write(66);var b=${sink};a.writeTo(b);`,
    "b.toString()"
  );
  for (const [sig, arg] of [
    ["char", "'树'"],
    ["java.lang.CharSequence", '"Q字"'],
    ["java.lang.CharSequence,int,int", '"A字C",1,3']
  ]) {
    write(`append(${sig})`, `a.append(${arg}).append('!');`);
  }
  if (print) {
    add("checkError()", "a.write(65);", "a.checkError()");
    write("println()", "a.write(65);a.println();");
    for (const [type, arg] of [
      ["int", "-62"],
      ["long", "new java.util.concurrent.atomic.AtomicLong(123).get()"],
      ["float", "-2.5f"],
      ["double", "1.5"],
      ["boolean", "false"],
      ["java.lang.String", '"🌱Z"'],
      ["char", "'A'"],
      ["char[]", "new char[]{'B','C'}"],
      ["java.lang.Object", "v"]
    ]) {
      for (const fn of ["print", "println"]) {
        write(
          `${fn}(${type})`,
          (arg === "v" ? 'Object v="word";' : "") + `a.${fn}(${arg});`
        );
      }
    }
  }
  if (name === "DataOutputStream" || name === "DataOutput") {
    for (const [sig, arg] of [
      ["Boolean(boolean)", "true"],
      ["Byte(int)", "511"],
      ["Char(int)", "259"],
      ["Short(int)", "-353"],
      ["Int(int)", "16909060"],
      ["Long(long)", "-77"],
      ["Bytes(java.lang.String)", '"abc树"'],
      ["Chars(java.lang.String)", '"abc树"'],
      ["UTF(java.lang.String)", '"A中🌱"']
    ]) {
      write("write" + sig, `a.write${sig.split("(")[0]}(${arg});`);
    }
  }
}
for (const [owner, fn] of [
  ["Writer", "nullWriter"],
  ["OutputStream", "nullOutputStream"]
]) {
  probe(
    `${owner}.${fn}()`,
    `var a=java.io.${owner}.${fn}();a.write(42);a.close();boolean fail=false;try{a.write(42);}catch(Exception e){fail=true;}`,
    "fail"
  );
}
