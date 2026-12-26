import type { Case } from "./cases.ts";

export const archives: Case[] = [];
const zip = "java.util.zip.",
  jar = "java.util.jar.",
  entry = zip + "ZipEntry",
  jarEntry = jar + "JarEntry",
  attrs = jar + "Attributes",
  name = attrs + ".Name",
  manifest = jar + "Manifest",
  fileTime = "java.nio.file.attribute.FileTime",
  bytes = "new byte[]{0,65,-1,66,67}",
  buffer = "java.nio.ByteBuffer",
  source = "java.io.InputStream",
  sink = "java.io.OutputStream",
  checksum = zip + "Checksum",
  S = "java.lang.String",
  O = "java.lang.Object";

function group(owner: string, initial: string) {
  return (signature: string, expression: string, steps = "", checkedCase = false) => {
    const api = owner + "." + signature;
    const body = initial + steps;
    archives.push({
      id: "archives-" + api,
      api,
      section: "",
      batch: true,
      setup: checkedCase
        ? `String result;try{${body}result=""+(${expression});}catch(Exception e){throw new RuntimeException();}`
        : body,
      expression: checkedCase ? "result" : expression
    });
  };
}

const checked = "var data=" + bytes + ";";
for (const cls of ["CRC32", "CRC32C", "Adler32", "Checksum"]) {
  const owner = zip + cls;
  const add = group(
    owner,
    checked + `${owner} c=new ${zip}${cls === "Checksum" ? "CRC32" : cls}();`
  );
  if (cls !== "Checksum") {
    add(cls + "()", "c.getValue()");
  } else {
    add("update(byte[])", "c.getValue()", "c.update(data);");
  }
  add("getValue()", "c.getValue()", "c.update(data);");
  add("reset()", "c.getValue()", "c.update(data);c.reset();");
  add("update(int)", "c.getValue()", "c.update(-1);c.update(321);");
  add("update(byte[],int,int)", "c.getValue()", "c.update(data,1,3);");
  add(
    `update(${buffer})`,
    'c.getValue()+":"+b.position()',
    `var b=${buffer}.wrap(data);b.position(1);c.update(b);`
  );
}
const out = "var out=new java.io.ByteArrayOutputStream();";
const input = "var src=new java.io.ByteArrayInputStream(data);";
for (const read of [true, false]) {
  let cls = read ? "CheckedInputStream" : "CheckedOutputStream";
  let add = group(
    zip + cls,
    checked +
      out +
      input +
      `var c=new ${zip}CRC32();var x=new ${zip}${cls}(${read ? "src" : "out"},c);`
  );
  add(`${cls}(${read ? source : sink},${checksum})`, "x.getChecksum()==c");
  add(
    "getChecksum()",
    "x.getChecksum().getValue()",
    read ? "x.read();x.read();" : "x.write(65);",
    true
  );
  if (read) {
    add("read()", 'x.read()+":"+c.getValue()', "x.read();", true);
    add(
      "read(byte[],int,int)",
      'n+":"+data[2]+":"+c.getValue()',
      "int n=x.read(data,1,2);",
      true
    );
    add("skip(long)", 'x.skip(3)+":"+c.getValue()', "", true);
  } else {
    add("write(int)", 'out.size()+":"+c.getValue()', "x.write(321);", true);
    add(
      "write(byte[],int,int)",
      'out.size()+":"+c.getValue()',
      "x.write(data,1,3);",
      true
    );
  }
}
const ent = `var z=new ${entry}("path/file.txt");`;
const z = group(entry, ent);
z(`ZipEntry(${S})`, "z.getName()");
z(`ZipEntry(${entry})`, `new ${entry}(z).getComment()`, 'z.setComment("memo");');
z("clone()", "z.clone().toString()");
z("hashCode()", "z.hashCode()");
z("isDirectory()", `new ${entry}("dir/").isDirectory()`);
z("getName()", "z.getName()");
z("toString()", "z.toString()");
for (const [key, type, val] of [
  ["Method", "int", "8"],
  ["Size", "long", "1048576L"],
  ["CompressedSize", "long", "712L"],
  ["Crc", "long", "4294967295L"],
  ["Time", "long", "1700000000123L"],
  ["Comment", S, '"info"']
]) {
  z(`get${key}()`, `z.get${key}()`);
  z(`set${key}(${type})`, `z.get${key}()`, `z.set${key}(${val});`);
}
z("getExtra()", "z.getExtra()==null");
z("setExtra(byte[])", "z.getExtra()[0]", "z.setExtra(new byte[]{42,0,0,0});");
for (const key of ["CreationTime", "LastAccessTime", "LastModifiedTime"]) {
  z(`get${key}()`, `z.get${key}()==null`);
  z(
    `set${key}(${fileTime})`,
    `z.get${key}().toMillis()`,
    `z.set${key}(${fileTime}.fromMillis(123456789L));`
  );
}
const local = "z.setTimeLocal(java.time.LocalDateTime.of(2024,2,29,13,15,18));";
z("getTimeLocal()", "z.getTimeLocal().getDayOfMonth()", local);
z("setTimeLocal(java.time.LocalDateTime)", "z.getTimeLocal().getHour()", local);
const j = group(jarEntry, ent + `var a=new ${jarEntry}(z);`);
j(`JarEntry(${S})`, `new ${jarEntry}("res/").isDirectory()`);
j(`JarEntry(${entry})`, "a.getName()");
j(`JarEntry(${jarEntry})`, `new ${jarEntry}(a).getComment()`, 'a.setComment("tag");');
j("getRealName()", "a.getRealName()");
for (const key of ["Certificates", "CodeSigners", "Attributes"]) {
  j(`get${key}()`, `a.get${key}()==null`, "", true);
}
const ni = `var k=new ${name}("Main-Class");`;
const key = group(name, ni);
key(`Name(${S})`, "k.toString()");
key(`equals(${O})`, `k.equals(new ${name}("main-class"))`);
key("hashCode()", "k.hashCode()");
const attr = `var a=new ${attrs}();a.putValue("Main-Class","demo.Main");`;
const a = group(attrs, ni + attr);
a("Attributes()", "a.size()");
a("Attributes(int)", `new ${attrs}(4).isEmpty()`);
a(`Attributes(${attrs})`, `new ${attrs}(a).getValue(k)`);
a("clear()", "a.isEmpty()", "a.clear();");
a("clone()", "a.equals(a.clone())");
a(`containsKey(${O})`, `a.containsKey(new ${name}("main-class"))`);
a(`containsValue(${O})`, 'a.containsValue("demo.Main")');
a(`equals(${O})`, `a.equals(new ${attrs}(a))`);
a(`get(${O})`, "a.get(k)");
a(`getValue(${S})`, 'a.getValue("MAIN-class")');
a(`getValue(${name})`, "a.getValue(k)");
a("hashCode()", "a.hashCode()");
a("isEmpty()", "a.isEmpty()");
a(`put(${O},${O})`, 'a.put(k,"demo.Other")');
a(`putValue(${S},${S})`, 'a.putValue("main-class","new")');
a(
  "putAll(java.util.Map)",
  'a.getValue("Created-By")',
  `var other=new ${attrs}();other.putValue("Created-By","test");a.putAll(other);`
);
a(`remove(${O})`, "a.remove(k)");
a("size()", "a.size()", 'a.putValue("main-class","changed");');
for (const m of ["keySet", "values", "entrySet"]) {
  a(m + "()", `a.${m}().size()`);
}
const mf = `var m=new ${manifest}();m.getMainAttributes().putValue("Manifest-Version","1.0");m.getMainAttributes().putValue("Main-Class","demo.Main");`;
const section = attr + 'm.getEntries().put("item",a);';
const m = group(manifest, mf);
m("Manifest()", "m.getMainAttributes().size()");
m(
  `Manifest(${manifest})`,
  `new ${manifest}(m).getMainAttributes().getValue("main-class")`
);
m(
  "clear()",
  "m.getMainAttributes().size()+m.getEntries().size()",
  section + "m.clear();"
);
m("clone()", "m.equals(m.clone())");
m(`equals(${O})`, `m.equals(new ${manifest}(m))`, section);
m("hashCode()", "m.hashCode()", section);
m(`getAttributes(${S})`, 'm.getAttributes("item").getValue("Main-Class")', section);
m("getEntries()", "m.getEntries().size()", section);
m("getMainAttributes()", 'm.getMainAttributes().getValue("main-class")');
const write =
  section +
  out +
  "m.write(out);var inStream=new java.io.ByteArrayInputStream(out.toByteArray());";
m(`write(${sink})`, 'out.toString().replace("\\r\\n","|")', write, true);
m(
  `Manifest(${source})`,
  `new ${manifest}(inStream).getAttributes("item").getValue("main-class")`,
  write,
  true
);
m(
  `read(${source})`,
  'm.getMainAttributes().getValue("Main-Class")',
  write + "m.clear();m.read(inStream);",
  true
);
const utf = "java.nio.charset.StandardCharsets.UTF_8",
  charset = "java.nio.charset.Charset";
const zo = zip + "ZipOutputStream",
  zi = zip + "ZipInputStream",
  jo = jar + "JarOutputStream",
  ji = jar + "JarInputStream";
const open = out + `var w=new ${zo}(out);` + ent;
const payload = "w.putNextEntry(z);w.write(data,1,3);w.closeEntry();";
const store =
  "var c=new java.util.zip.CRC32();c.update(data,1,3);z.setSize(3);z.setCrc(c.getValue());w.setMethod(0);";
const packet = "w.close();var src=new java.io.ByteArrayInputStream(out.toByteArray());";
const read = `var r=new ${zi}(src);var e=r.getNextEntry();`;
const writer = group(zo, checked + open);
writer(`ZipOutputStream(${sink})`, "out.size()", "w.close();", true);
writer(
  `ZipOutputStream(${sink},${charset})`,
  "out.size()",
  `var other=new ${zo}(out,${utf});other.finish();`,
  true
);
writer("finish()", "out.size()", "w.finish();w.finish();", true);
writer("close()", "out.size()", "w.close();w.close();", true);
writer("closeEntry()", "z.getSize()", payload, true);
writer(`putNextEntry(${entry})`, "e.getName()", payload + packet + read, true);
writer("setMethod(int)", "e.getMethod()", store + payload + packet + read, true);
writer("setLevel(int)", "r.read()", "w.setLevel(1);" + payload + packet + read, true);
writer(`setComment(${S})`, "out.size()", 'w.setComment("zip");w.finish();', true);
writer(
  "write(byte[],int,int)",
  'r.read()+":"+r.read()+":"+r.read()',
  payload + packet + read,
  true
);
const encoded = checked + open + payload + packet;
const reader = group(zi, encoded + read);
reader(`ZipInputStream(${source})`, "e.getName()", "", true);
group(zi, encoded)(
  `ZipInputStream(${source},${charset})`,
  `new ${zi}(src,${utf}).getNextEntry().getName()`,
  "",
  true
);
reader("getNextEntry()", "r.getNextEntry()==null", "", true);
reader("available()", "r.available()", "", true);
reader("closeEntry()", "r.available()", "r.closeEntry();", true);
reader(
  "close()",
  "failed",
  "r.close();boolean failed=false;try{r.read();}catch(Exception ignored){failed=true;}",
  true
);
reader("read()", "r.read()", "r.read();", true);
reader("read(byte[],int,int)", 'r.read(data,1,3)+":"+data[2]', "", true);
reader("readAllBytes()", "r.readAllBytes().length", "", true);
reader("readNBytes(int)", "r.readNBytes(2)[1]", "", true);
reader("readNBytes(byte[],int,int)", 'r.readNBytes(data,0,2)+":"+data[1]', "", true);
reader("skip(long)", 'r.skip(2)+":"+r.read()', "", true);
reader("skipNBytes(long)", "r.read()", "r.skipNBytes(2);", true);
reader(
  `transferTo(${sink})`,
  'r.transferTo(dst)+":"+dst.size()',
  "var dst=new java.io.ByteArrayOutputStream();",
  true
);
const jarOpen =
  checked +
  out +
  mf +
  section +
  `var w=new ${jo}(out,m);var z=new ${jarEntry}("item");`;
const jarBytes = jarOpen + payload + packet;
const jarRead = `var r=new ${ji}(src);`;
group(jo, out)(
  `JarOutputStream(${sink})`,
  "out.size()",
  `var w=new ${jo}(out);w.close();`,
  true
);
const jw = group(jo, jarBytes + jarRead);
jw(
  `JarOutputStream(${sink},${manifest})`,
  'r.getManifest().getMainAttributes().getValue("main-class")',
  "",
  true
);
jw(`putNextEntry(${entry})`, "r.getNextJarEntry().getRealName()", "", true);
const jr = group(ji, jarBytes + jarRead);
jr(`JarInputStream(${source})`, "r.getManifest()!=null", "", true);
group(ji, jarBytes)(
  `JarInputStream(${source},boolean)`,
  `new ${ji}(src,false).getNextEntry().getName()`,
  "",
  true
);
jr("getManifest()", "r.getManifest().getEntries().size()", "", true);
jr("getNextEntry()", "r.getNextEntry().getName()", "", true);
jr(
  "getNextJarEntry()",
  'r.getNextJarEntry().getAttributes().getValue("Main-Class")',
  "",
  true
);
jr(
  "read(byte[],int,int)",
  'r.read(data,0,3)+":"+data[1]',
  "r.getNextJarEntry();",
  true
);
const gz = zip + "GZIPOutputStream",
  gun = zip + "GZIPInputStream";
for (const [sig, args] of [
  ["", ""],
  [",int", ",64"],
  [",boolean", ",true"],
  [",int,boolean", ",128,false"]
]) {
  group(gz, checked + out)(
    `GZIPOutputStream(${sink}${sig})`,
    `new ${gun}(src).readAllBytes().length`,
    `var w=new ${gz}(out${args});w.write(data,0,2);w.flush();w.write(data,2,3);` +
      packet,
    true
  );
}
const gzip = checked + out + `var w=new ${gz}(out);w.write(data,1,3);`;
group(gz, gzip)(
  "finish()",
  `new ${gun}(new java.io.ByteArrayInputStream(out.toByteArray())).read()`,
  "w.finish();w.finish();",
  true
);
group(gz, gzip + packet)(
  "write(byte[],int,int)",
  `new ${gun}(src).readAllBytes().length`,
  "",
  true
);
const gr = group(gun, gzip + packet + `var r=new ${gun}(src);`);
gr(`GZIPInputStream(${source})`, "r.read()", "", true);
group(gun, gzip + packet)(
  `GZIPInputStream(${source},int)`,
  `new ${gun}(src,32).read()`,
  "",
  true
);
gr("read(byte[],int,int)", 'r.read(data,0,3)+":"+data[1]', "", true);
gr(
  "close()",
  "failed",
  "r.close();boolean failed=false;try{r.read();}catch(Exception ignored){failed=true;}",
  true
);
const defOut = zip + "DeflaterOutputStream",
  defIn = zip + "DeflaterInputStream",
  infIn = zip + "InflaterInputStream";
const compressed = checked + out + `var w=new ${defOut}(out);w.write(data,1,3);`;
const unpack = `var r=new ${infIn}(new java.io.ByteArrayInputStream(out.toByteArray()));`;
const def = group(defOut, compressed);
def(`DeflaterOutputStream(${sink})`, "r.read()", "w.close();" + unpack, true);
group(defOut, checked + out)(
  `DeflaterOutputStream(${sink},boolean)`,
  "r.readAllBytes().length",
  `var w=new ${defOut}(out,true);w.write(5);w.flush();w.write(data);w.finish();` +
    unpack,
  true
);
def("write(int)", "r.read()", "w.write(255);w.finish();" + unpack + "r.skip(3);", true);
def("write(byte[],int,int)", "r.readAllBytes()[1]", "w.finish();" + unpack, true);
def("flush()", "out.size()", "w.flush();", true);
def("close()", "r.readAllBytes().length", "w.close();w.close();" + unpack, true);
def("finish()", "r.readAllBytes().length", "w.finish();w.finish();" + unpack, true);
for (const compress of [true, false]) {
  const owner = compress ? defIn : infIn;
  const add = group(
    owner,
    compress
      ? checked + input + `var r=new ${defIn}(src);`
      : compressed + "w.close();" + unpack
  );
  add(
    `${compress ? "Deflater" : "Inflater"}InputStream(${source})`,
    compress ? `new ${infIn}(r).readAllBytes().length` : "r.readAllBytes().length",
    "",
    true
  );
  add("read()", "r.read()", "", true);
  add("read(byte[],int,int)", 'r.read(data,0,2)+":"+data[1]', "", true);
  add("available()", "r.available()", "r.readAllBytes();", true);
  add("skip(long)", 'r.skip(1)+":"+r.read()', "", true);
  add("markSupported()", "r.markSupported()", "", true);
  add("mark(int)", "r.read()", "r.mark(5);", true);
  for (const method of ["reset", "close"]) {
    add(
      method + "()",
      "failed",
      (method === "close" ? "r.close();" : "") +
        "boolean failed=false;try{r." +
        (method === "reset" ? "reset" : "read") +
        "();}catch(Exception ex){failed=true;}",
      true
    );
  }
}
