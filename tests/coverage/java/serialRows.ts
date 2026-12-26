import type { Case } from "./cases.ts";

export const serialRows: Case[] = [];
const pkg = "javax.sql.rowset.serial.",
  sql = "java.sql.",
  str = "java.lang.String",
  obj = "java.lang.Object",
  bytes = "new byte[]{65,66,67,68,69}",
  chars = "new char[]{'a','b','c','d','e'}",
  blob = pkg + "SerialBlob",
  clob = pkg + "SerialClob";

function check(type: string, sig: string, setup: string, expr: string) {
  const api = type + "." + sig;
  serialRows.push({
    api,
    id: "serial-row-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("serial row failure");}`,
    expression: "out"
  });
}

for (const isBlob of [true, false]) {
  const name = isBlob ? "Blob" : "Clob",
    impl = pkg + "Serial" + name,
    iface = sql + name,
    array = isBlob ? "byte[]" : "char[]",
    data = isBlob ? bytes : chars,
    factory = `new ${impl}(${data})`,
    stream = isBlob ? "getBinaryStream" : "getCharacterStream",
    get = isBlob ? "getBytes" : "getSubString",
    set = isBlob ? "setBytes" : "setString",
    value = isBlob ? "new byte[]{81,82,83}" : '"QRS"',
    arg = isBlob ? "byte[]" : str,
    read = isBlob ? "a.getBytes(1,5)[2]" : "a.getSubString(1,5)",
    base = `var original=${factory};`;
  check(impl, `Serial${name}(${array})`, base, "original.length()");
  if (isBlob) {
    check(
      impl,
      `Serial${name}(${iface})`,
      base,
      `new ${impl}(original).${stream}().read()`
    );
  } else {
    check(
      impl,
      `Serial${name}(${iface})`,
      base +
        `boolean rejected=false;try{new ${impl}(original);}catch(java.sql.SQLException e){rejected=true;}`,
      "rejected"
    );
  }
  for (const method of ["hashCode()", "clone()", `equals(${obj})`]) {
    check(
      impl,
      method,
      base,
      method === "clone()"
        ? "original.clone()!=original && original.equals(original.clone())"
        : method === "hashCode()"
          ? "original.hashCode()"
          : `original.equals(${factory})`
    );
  }
  for (const type of [impl, iface]) {
    const pre = `${type} a=${factory};`;
    check(type, "length()", pre + "a.truncate(4);", "a.length()");
    check(
      type,
      "truncate(long)",
      pre + "a.truncate(2);",
      'a.length()+"/"+a.' + stream + "().read()"
    );
    check(
      type,
      "free()",
      pre +
        "a.free();boolean rejected=false;try{a.length();}catch(Exception gone){rejected=true;}",
      "rejected"
    );
    check(
      type,
      get + "(long,int)",
      pre,
      isBlob ? "a.getBytes(2,3)[2]" : "a.getSubString(2,3)"
    );
    check(type, stream + "()", pre, `a.${stream}().read()`);
    check(type, stream + "(long,long)", pre, `a.${stream}(2,3).read()`);
    check(
      type,
      `position(${arg},long)`,
      pre,
      `a.position(${isBlob ? "new byte[]{67,68}" : '"cd"'},2)`
    );
    check(
      type,
      `position(${iface},long)`,
      pre,
      `a.position(new ${impl}(${isBlob ? "new byte[]{66,67}" : "new char[]{'b','c'}"}),1)`
    );
    for (const offset of [true, false]) {
      check(
        type,
        `${set}(long,${arg}${offset ? ",int,int" : ""})`,
        pre + `int n=a.${set}(2,${value}${offset ? ",1,2" : ""});`,
        'n+"/"+' + read
      );
    }
    for (const method of isBlob
      ? ["setBinaryStream(long)"]
      : ["setCharacterStream(long)", "setAsciiStream(long)", "getAsciiStream()"]) {
      check(
        type,
        method,
        pre +
          `boolean rejected=false;try{a.${method.replace("long", "1")};}catch(java.sql.SQLException err){rejected=true;}`,
        'rejected+"/"+a.length()'
      );
    }
  }
}
const javaObject = pkg + "SerialJavaObject",
  jsetup = `var a=new ${javaObject}("column");`;
for (const [sig, expr] of [
  [`SerialJavaObject(${obj})`, "a.getObject()"],
  ["getObject()", '"stored="+a.getObject()'],
  [`equals(${obj})`, `a.equals(new ${javaObject}("column"))`],
  ["hashCode()", "a.hashCode()"],
  ["clone()", "a.clone()!=a && a.equals(a.clone())"]
]) {
  check(javaObject, sig, jsetup, expr);
}
const link = pkg + "SerialDatalink",
  url = "java.net.URL",
  urlValue = `new ${url}("https://127.0.0.1/path")`,
  lsetup = `var a=new ${link}(${urlValue});`;
for (const [sig, expr] of [
  [`SerialDatalink(${url})`, "a.getDatalink().getHost()"],
  ["getDatalink()", "a.getDatalink().toExternalForm()"],
  [`equals(${obj})`, `a.equals(new ${link}(${urlValue}))`],
  ["clone()", "a.clone()!=a && a.equals(a.clone())"]
]) {
  check(link, sig, lsetup, expr);
}
