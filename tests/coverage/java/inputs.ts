import fs from "node:fs";
import type { Case } from "./cases.ts";

export const inputs: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.io.",
  byteSource = "new java.io.ByteArrayInputStream(new byte[]{65,-3,67,68,69,70})",
  charSource = 'new java.io.StringReader("A树CDEF")';

function probe(api: string, setup: string, expression: string) {
  if (inventory.has(pkg + api)) {
    inputs.push({
      api: pkg + api,
      id: "inputs-" + api,
      section: "",
      batch: true,
      setup: `String result="";try{${setup}result=""+(${expression});}catch(Exception ex){throw new RuntimeException("unexpected I/O failure");}`,
      expression: "result"
    });
  }
}

for (const name of [
  "InputStream",
  "ByteArrayInputStream",
  "FilterInputStream",
  "BufferedInputStream",
  "PushbackInputStream",
  "SequenceInputStream",
  "DataInputStream",
  "Reader",
  "StringReader",
  "CharArrayReader",
  "FilterReader",
  "PushbackReader",
  "BufferedReader",
  "LineNumberReader"
]) {
  const chars = name.endsWith("Reader"),
    unit = chars ? "char" : "byte",
    stream = chars ? "java.io.Reader" : "java.io.InputStream",
    arg = chars ? charSource : byteSource,
    concrete =
      (
        {
          InputStream: "ByteArrayInputStream",
          Reader: "StringReader",
          FilterReader: "PushbackReader",
          FilterInputStream: "BufferedInputStream"
        } as Record<string, string>
      )[name] ?? name;
  const decl = concrete === name ? "var" : pkg + name;
  const array = `new ${unit}[]{65,66,67,68,69,70}`;
  const init =
    concrete === "ByteArrayInputStream" || concrete === "StringReader"
      ? arg
      : concrete === "CharArrayReader"
        ? `new java.io.CharArrayReader(${array})`
        : concrete === "SequenceInputStream"
          ? `new java.io.SequenceInputStream(${byteSource},${byteSource})`
          : `new java.io.${concrete}(${arg}${concrete === "DataInputStream" ? "" : ",4"})`;
  const base = `${decl} a=${init};`;
  function add(sig: string, expr: string, more = "", setup = base) {
    probe(`${name}.${sig}`, setup + more, expr);
  }
  if (name === concrete) {
    if (name === "ByteArrayInputStream" || name === "CharArrayReader") {
      add(`${name}(${unit}[])`, 'a.read()+"/"+a.read()');
      add(
        `${name}(${unit}[],int,int)`,
        'a.read()+"/"+a.read()+"/"+a.read()',
        "",
        `var a=new java.io.${name}(${array},2,2);`
      );
    } else if (name === "StringReader") {
      add("StringReader(java.lang.String)", 'a.read()+"/"+a.read()');
    } else if (name === "SequenceInputStream") {
      add(
        "SequenceInputStream(java.io.InputStream,java.io.InputStream)",
        "a.read()",
        "a.skip(6);"
      );
    } else {
      add(
        `${name}(${stream})`,
        'a.read()+"/"+a.read()',
        "",
        `var a=new java.io.${name}(${arg});`
      );
      add(`${name}(${stream},int)`, 'a.read()+"/"+a.read()');
    }
  }
  add("read()", 'a.read()+"/"+a.read()');
  add("available()", "a.available()", "a.read();a.read();");
  add("ready()", "a.ready()", "a.read();");
  for (const part of [false, true]) {
    const dest = `var v=new ${unit}[5];`;
    add(
      `read(${unit}[]${part ? ",int,int" : ""})`,
      'n+"/"+(v[1]+0)+"/"+(v[3]+0)+"/"+a.read()',
      dest + `int n=a.read(v${part ? ",1,3" : ""});`
    );
  }
  add(
    "read(java.nio.CharBuffer)",
    'n+"/"+v.position()+"/"+(v.get(1)+0)',
    "var v=java.nio.CharBuffer.allocate(3);int n=a.read(v);"
  );
  add("skip(long)", 'a.skip(3)+"/"+a.read()');
  add("skipNBytes(long)", "a.read()", "a.skipNBytes(4);");
  add("markSupported()", "a.markSupported()");
  const push = concrete.startsWith("Pushback");
  if (!push) {
    for (const fn of ["mark(int)", "reset()"]) {
      add(
        fn,
        'first+"/"+a.read()',
        "a.read();a.mark(6);int first=a.read();a.read();a.reset();"
      );
    }
  } else {
    if (!chars) {
      add("mark(int)", 'a.markSupported()+"/"+a.read()', "a.mark(4);");
    } else {
      add(
        "mark(int)",
        "failed",
        "boolean failed=false;try{a.mark(4);}catch(Exception e){failed=true;}"
      );
    }
    add(
      "reset()",
      "failed",
      "boolean failed=false;try{a.reset();}catch(Exception e){failed=true;}"
    );
  }
  add(
    "close()",
    "closed",
    "a.read();a.close();boolean closed=false;try{a.read();}catch(Exception e){closed=true;}"
  );
  add(
    "readAllBytes()",
    'v.length+"/"+v[0]+"/"+a.read()',
    "a.read();var v=a.readAllBytes();"
  );
  add("readNBytes(int)", 'v.length+"/"+v[1]+"/"+a.read()', "var v=a.readNBytes(3);");
  add(
    "readNBytes(byte[],int,int)",
    'n+"/"+v[2]+"/"+a.read()',
    "var v=new byte[5];int n=a.readNBytes(v,1,3);"
  );
  if (push) {
    add("unread(int)", 'a.read()+"/"+a.read()', "a.read();a.unread(99);");
    for (const part of [true, false]) {
      add(
        `unread(${unit}[]${part ? ",int,int" : ""})`,
        'a.read()+"/"+a.read()+"/"+a.read()',
        `a.unread(new ${unit}[]{11,12,13}${part ? ",1,2" : ""});`
      );
    }
  }
  if (["BufferedReader", "LineNumberReader"].includes(name)) {
    const lines = `var a=new java.io.${name}(new java.io.StringReader("a\\r\\nbb\\rc\\nd"),2);`;
    add(
      "readLine()",
      'a.readLine()+"/"+a.readLine()+"/"+a.readLine()+"/"+a.readLine()',
      "",
      lines
    );
    add(
      "setLineNumber(int)",
      "a.getLineNumber()",
      "a.setLineNumber(5);a.readLine();",
      lines
    );
    add("getLineNumber()", "a.getLineNumber()", "a.readLine();a.readLine();", lines);
  }
}
for (const [owner, fn] of [
  ["Reader", "nullReader"],
  ["InputStream", "nullInputStream"]
]) {
  probe(`${owner}.${fn}()`, "", `java.io.${owner}.${fn}().read()`);
}
for (const owner of ["DataInput", "DataInputStream"]) {
  const base = `${owner === "DataInput" ? "java.io.DataInput" : "var"} a=new java.io.DataInputStream(new java.io.ByteArrayInputStream(new byte[]{-3,2,3,4,5,6,7,8}));`;
  for (const fn of [
    "readByte",
    "readUnsignedByte",
    "readBoolean",
    "readChar",
    "readShort",
    "readUnsignedShort",
    "readInt"
  ]) {
    probe(
      owner + "." + fn + "()",
      base,
      `(a.${fn}()+${fn === "readBoolean" ? '""' : "0"})+"/"+a.readUnsignedByte()`
    );
  }
  probe(owner + ".skipBytes(int)", base, 'a.skipBytes(3)+"/"+a.readByte()');
  for (const part of [false, true]) {
    probe(
      `${owner}.readFully(byte[]${part ? ",int,int" : ""})`,
      base + `var v=new byte[4];a.readFully(v${part ? ",1,2" : ""});`,
      'v[1]+"/"+v[2]+"/"+a.readByte()'
    );
  }
  const utf = `${owner === "DataInput" ? "java.io.DataInput" : "var"} a=new java.io.DataInputStream(new java.io.ByteArrayInputStream(new byte[]{0,6,65,-64,-128,-28,-72,-83}));`;
  probe(
    owner + ".readUTF()",
    utf + "String s=a.readUTF();",
    's.length()+"/"+(s.charAt(1)+0)+"/"+(s.charAt(2)+0)'
  );
}
for (const type of [
  "InputStream",
  "ByteArrayInputStream",
  "BufferedInputStream",
  "PushbackInputStream",
  "SequenceInputStream",
  "Reader"
]) {
  const dst = type === "Reader" ? "Writer" : "OutputStream",
    out =
      type === "Reader"
        ? "new java.io.StringWriter()"
        : "new java.io.ByteArrayOutputStream()",
    stream =
      type === "Reader"
        ? charSource
        : type === "InputStream" || type === "ByteArrayInputStream"
          ? byteSource
          : `new java.io.${type}(${byteSource}${type === "SequenceInputStream" ? "," + byteSource : ""})`;
  probe(
    type + `.transferTo(java.io.${dst})`,
    `java.io.${type} a=${stream};a.read();var b=${out};var n=a.transferTo(b);`,
    'n+"/"+a.read()+"/"+' + (type === "Reader" ? "b.toString()" : "b.size()")
  );
}
for (const owner of ["DataInput", "DataInputStream"]) {
  probe(
    owner + ".readLine()",
    `${owner === "DataInput" ? "java.io.DataInput" : "var"} a=new java.io.DataInputStream(new java.io.ByteArrayInputStream(new byte[]{65,13,10,66,10}));`,
    'a.readLine()+"/"+a.readLine()'
  );
  probe(
    owner + ".readLong()",
    `${owner === "DataInput" ? "java.io.DataInput" : "var"} a=new java.io.DataInputStream(new java.io.ByteArrayInputStream(new byte[]{-1,-1,-1,-1,-1,-1,-1,-5}));`,
    "a.readLong()"
  );
}
