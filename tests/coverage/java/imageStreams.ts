import type { Case } from "./cases.ts";
export const imageStreams: Case[] = [];
const pkg = "javax.imageio.stream.",
  input = pkg + "ImageInputStream",
  output = pkg + "ImageOutputStream",
  memoryIn = pkg + "MemoryCacheImageInputStream",
  memoryOut = pkg + "MemoryCacheImageOutputStream",
  buffer = pkg + "IIOByteBuffer",
  str = "java.lang.String";
function add(type: string, sig: string, setup: string, expr: string) {
  const api = type + "." + sig;
  imageStreams.push({
    api,
    id: "image-stream-" + api,
    section: "",
    batch: true,
    setup: `String r="";try{${setup}r=""+(${expr});}catch(Exception e){throw new RuntimeException("Image stream error");}`,
    expression: "r"
  });
}
const data = "new byte[]{65,-3,67,68,13,10,69,70}",
  little = "java.nio.ByteOrder.LITTLE_ENDIAN",
  big = "java.nio.ByteOrder.BIG_ENDIAN";
const source = (owner: string, bytes = data) =>
  `${owner} a=new ${memoryIn}(new java.io.ByteArrayInputStream(${bytes}));`;
const sink = (owner: string) =>
  `var dst=new java.io.ByteArrayOutputStream();${owner} a=new ${memoryOut}(dst);`;
const sample = `new ${buffer}(${data},1,4)`;
for (const [sig, expr, op] of [
  ["IIOByteBuffer(byte[],int,int)", "a.getOffset()+a.getLength()"],
  ["getData()", "a.getData()[1]"],
  ["getLength()", "a.getLength()"],
  ["getOffset()", "a.getOffset()"],
  ["setLength(int)", "a.getLength()", "a.setLength(2);"],
  ["setOffset(int)", "a.getOffset()", "a.setOffset(3);"],
  ["setData(byte[])", "a.getData()[1]", "a.setData(new byte[]{9,8,7});"]
])
  add(buffer, sig, `var a=${sample};` + (op || ""), expr);
for (const owner of [input, input + "Impl", memoryIn, memoryOut]) {
  const out = owner === memoryOut;
  const init = out ? sink(owner) + `a.write(${data});a.seek(0);` : source(owner);
  const test = (sig: string, expr: string, op = "") => add(owner, sig, init + op, expr);
  for (const name of ["isCached", "isCachedFile", "isCachedMemory"])
    test(name + "()", `a.${name}()`);
  test("read()", 'a.read()+"/"+a.read()');
  test("read(byte[],int,int)", 'a.read(b,1,3)+"/"+b[2]', "byte[] b=new byte[5];");
  test(
    "flushBefore(long)",
    out ? "dst.size()" : "a.getFlushedPosition()",
    "a.read();a.read();a.flushBefore(1);"
  );
  test(
    "close()",
    out ? "dst.size()" : "failed",
    "a.close();boolean failed=false;try{a.read();}catch(Exception ex){failed=true;}"
  );
  if (out) {
    test("MemoryCacheImageOutputStream(java.io.OutputStream)", "a.read()");
    test("length()", "a.length()");
    test("write(int)", "a.read()", "a.write(17);a.seek(0);");
    test("write(byte[],int,int)", "a.read()", `a.write(${data},1,3);a.seek(0);`);
    continue;
  }
  if (owner === memoryIn) {
    test("MemoryCacheImageInputStream(java.io.InputStream)", "a.read()");
    continue;
  }
  for (const [sig, op, expr] of [
    ["getByteOrder()", "", `a.getByteOrder()==${big}`],
    [
      "setByteOrder(java.nio.ByteOrder)",
      `a.setByteOrder(${little});`,
      "a.readUnsignedShort()"
    ],
    ["setBitOffset(int)", "a.setBitOffset(1);", "a.readBit()"],
    ["getBitOffset()", "a.readBits(11);", "a.getBitOffset()"],
    ["getStreamPosition()", "a.readBits(17);", "a.getStreamPosition()"],
    ["flush()", "a.readInt();a.flush();", "a.getFlushedPosition()"],
    ["getFlushedPosition()", "a.readInt();a.flushBefore(2);", "a.getFlushedPosition()"],
    ["mark()", "a.readBit();a.mark();a.readInt();a.reset();", "a.getBitOffset()"],
    ["reset()", "a.mark();a.readInt();a.mark();a.read();a.reset();", "a.read()"],
    ["seek(long)", "a.seek(3);", "a.read()"],
    ["skipBytes(int)", "", 'a.skipBytes(3)+"/"+a.read()'],
    ["skipBytes(long)", "", 'a.skipBytes(2L)+"/"+a.read()'],
    ["readBit()", "a.setBitOffset(1);", "a.readBit()"],
    ["readBits(int)", "a.readBit();", "a.readBits(10)"],
    ["read(byte[])", "byte[] b=new byte[6];", 'a.read(b)+"/"+b[1]'],
    ["readFully(byte[])", "byte[] b=new byte[6];a.readFully(b);", "b[2]"],
    ["readFully(byte[],int,int)", "byte[] b=new byte[5];a.readFully(b,1,3);", "b[2]"],
    [
      `readBytes(${buffer},int)`,
      `var b=${sample};a.readBytes(b,3);`,
      'b.getLength()+"/"+b.getData()[1]'
    ],
    ["readLine()", "a.seek(2);", 'a.readLine()+"/"+a.read()'],
    ["length()", "", "a.length()"]
  ])
    test(sig, expr, op);
  for (const name of [
    "UnsignedByte",
    "Byte",
    "Boolean",
    "UnsignedShort",
    "Short",
    "UnsignedInt",
    "Int",
    "Char"
  ])
    test(
      `read${name}()`,
      name === "Char" ? "a.readChar()==16893" : `a.read${name}()`,
      "a.seek(" + (name === "Char" ? 0 : 1) + ");"
    );
  for (const [name, bytes, expected] of [
    ["Float", "63,-64,0,0", "1.5f"],
    ["Double", "63,-8,0,0,0,0,0,0", "1.5"],
    ["Long", "0,0,0,1,0,0,0,7", "4294967303L"],
    ["UTF", "0,3,65,66,67", '"ABC"']
  ])
    add(
      owner,
      `read${name}()`,
      source(owner, `new byte[]{${bytes}}`),
      name === "UTF" ? "a.readUTF()" : `a.read${name}()==${expected}`
    );
}
for (const owner of [output, output + "Impl"]) {
  const test = (sig: string, op: string, expr: string) =>
    add(owner, sig, sink(owner) + op + "a.seek(0);", expr);
  if (owner === output)
    add(
      owner,
      "flushBefore(long)",
      sink(owner) + "a.writeInt(123);a.flushBefore(2);",
      "dst.size()"
    );
  for (const [sig, op, expr] of [
    ["write(int)", "a.write(255);", "a.read()"],
    ["write(byte[])", `a.write(${data});`, "a.readUnsignedShort()"],
    ["write(byte[],int,int)", `a.write(${data},1,3);`, "a.readUnsignedShort()"],
    ["writeBit(int)", "a.writeBit(1);a.writeBit(0);", "a.read()"],
    ["writeBits(long,int)", "a.writeBits(1234,12);", "a.readBits(12)"],
    ["writeBoolean(boolean)", "a.writeBoolean(true);", "a.read()"],
    ["writeByte(int)", "a.writeByte(-53);", "a.read()"],
    [`writeBytes(${str})`, 'a.writeBytes("AZ");', "a.readUnsignedShort()"],
    [`writeChars(${str})`, 'a.writeChars("AB");', "a.readInt()"],
    [`writeUTF(${str})`, 'a.writeUTF("café");', "a.readUTF()"],
    [
      "writeChars(char[],int,int)",
      "a.writeChars(new char[]{'a','b','c'},1,2);",
      "a.readUnsignedShort()"
    ]
  ])
    test(sig, op, expr);
  for (const [type, v] of [
    ["Short", "1234"],
    ["Char", "65"],
    ["Int", "305419896"],
    ["Long", "4294967303L"],
    ["Float", "1.5f"],
    ["Double", "-2.5"]
  ]) {
    const scalar = ["Short", "Char"].includes(type) ? "int" : type.toLowerCase();
    test(
      `write${type}(${scalar})`,
      `a.setByteOrder(${little});a.write${type}(${v});`,
      "a.read()"
    );
    if (type !== "Char")
      test(
        `write${type}s(${type.toLowerCase()}[],int,int)`,
        `a.write${type}s(new ${type.toLowerCase()}[]{0,${v},0},1,2);`,
        `a.read${type}()==${v}`
      );
  }
}
for (const owner of [input, input + "Impl"])
  for (const [type, bytes, expected] of [
    ["char", "0,65", "65"],
    ["short", "-1,-2", "-2"],
    ["int", "0,1,0,1", "65537"],
    ["long", "0,0,0,1,0,0,0,0", "4294967296L"],
    ["float", "63,-64,0,0", "1.5f"],
    ["double", "63,-8,0,0,0,0,0,0", "1.5"]
  ])
    add(
      owner,
      `readFully(${type}[],int,int)`,
      source(owner, `new byte[]{${bytes}}`) +
        `${type}[] b=new ${type}[3];a.readFully(b,1,1);`,
      `b[1]==${expected}`
    );
