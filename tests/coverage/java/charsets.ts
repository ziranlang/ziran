import type { Case } from "./cases.ts";

export const charsets: Case[] = [];
const pkg = "java.nio.charset.",
  cs = pkg + "Charset",
  sc = pkg + "StandardCharsets",
  cr = pkg + "CoderResult",
  act = pkg + "CodingErrorAction",
  str = "java.lang.String",
  utf = sc + ".UTF_8",
  latin = sc + ".ISO_8859_1",
  ascii = sc + ".US_ASCII";

function check(owner: string, sig: string, expr: string, setup = "") {
  const api = owner + "." + sig;
  charsets.push({
    api,
    id: "charset-" + api,
    section: "",
    batch: true,
    setup,
    expression: expr
  });
}

for (const name of [
  "UTF_8",
  "UTF_16",
  "UTF_16BE",
  "UTF_16LE",
  "US_ASCII",
  "ISO_8859_1"
]) {
  check(
    sc,
    name,
    'c.name()+"/"+data.length+"/"+new String(data,c)',
    `var c=${sc}.${name};String s="aé🌱";byte[] data=s.getBytes(c);`
  );
}
check(
  str,
  `getBytes(${cs})`,
  'data.length+"/"+data[2]',
  `String s="aé🌱";var data=s.getBytes(${utf});`
);
const data = "byte[] bytes=new byte[]{(byte)65,(byte)-61,(byte)-87,(byte)66};";
check(str, `String(byte[],${cs})`, `new String(bytes,${utf})`, data);
check(str, `String(byte[],int,int,${cs})`, `new String(bytes,1,2,${utf})`, data);
check(
  "java.net.URLEncoder",
  `encode(${str},${cs})`,
  `java.net.URLEncoder.encode("a é",${latin})`
);
check(
  "java.net.URLDecoder",
  `decode(${str},${cs})`,
  `java.net.URLDecoder.decode("a+%E9",${latin})`
);
for (const op of [
  "name",
  "toString",
  "displayName",
  "hashCode",
  "isRegistered",
  "canEncode"
]) {
  check(cs, op + "()", `${utf}.${op}()`);
}
check(
  cs,
  "displayName(java.util.Locale)",
  `${utf}.displayName(java.util.Locale.ENGLISH)`
);
check(cs, `contains(${cs})`, `${utf}.contains(${ascii}) && !${ascii}.contains(${utf})`);
check(cs, `equals(java.lang.Object)`, `${utf}.equals(${cs}.forName("utf8"))`);
check(cs, `compareTo(${cs})`, `${utf}.compareTo(${ascii})`);
check(cs, "defaultCharset()", `${cs}.defaultCharset().name()`);
check(cs, `forName(${str})`, `${cs}.forName("utf8").name()`);
check(cs, `forName(${str},${cs})`, `${cs}.forName("x-ziran-unknown",${latin}).name()`);
check(
  cs,
  `isSupported(${str})`,
  `${cs}.isSupported("UTF-16LE") && !${cs}.isSupported("x-ziran-unknown")`
);
check(
  cs,
  `encode(${str})`,
  'b.remaining()+"/"+b.get(2)',
  `var b=${utf}.encode("aé🌱");`
);
check(
  cs,
  "encode(java.nio.CharBuffer)",
  'v.remaining()+"/"+b.get(1)',
  `var v=java.nio.CharBuffer.wrap(new char[]{'a','b','c'});var b=${utf}.encode(v);`
);
check(
  cs,
  "decode(java.nio.ByteBuffer)",
  's.toString()+"/"+b.remaining()',
  data + `var b=java.nio.ByteBuffer.wrap(bytes);var s=${utf}.decode(b);`
);
for (const name of ["REPORT", "IGNORE", "REPLACE"]) {
  check(act, name, `${act}.${name}.toString()`);
}
check(act, "toString()", `${act}.REPLACE.toString()`);
for (const v of ["UNDERFLOW", "OVERFLOW"]) {
  check(cr, v, `${cr}.${v}.toString()`);
}
for (const [method, source] of [
  ["isError", "malformedForLength(3)"],
  ["isMalformed", "malformedForLength(2)"],
  ["isUnderflow", "UNDERFLOW"],
  ["isOverflow", "OVERFLOW"],
  ["isUnmappable", "unmappableForLength(3)"],
  ["length", "unmappableForLength(5)"],
  ["toString", "malformedForLength(3)"]
]) {
  check(cr, method + "()", `${cr}.${source}.${method}()`);
}
for (const name of ["malformedForLength", "unmappableForLength"]) {
  check(cr, name + "(int)", `${cr}.${name}(4).toString()`);
}
check(
  cr,
  "throwException()",
  "caught",
  `boolean caught=false;try{${cr}.malformedForLength(3).throwException();}catch(Exception e){caught=true;}`
);
for (const kind of ["Encoder", "Decoder"]) {
  const enc = kind === "Encoder",
    type = cs + kind,
    setup = `var a=${utf}.new${kind}();`;
  check(cs, `new${kind}()`, "a.charset().name()", setup);
  check(type, "charset()", "a.charset().name()", setup);
  check(type, "reset()", "a.reset()==a", setup);
  check(type, "replacement()", enc ? "a.replacement()[0]" : "a.replacement()", setup);
  for (const [method, action] of [
    ["MalformedInput", "IGNORE"],
    ["UnmappableCharacter", "REPLACE"]
  ]) {
    const get = method[0].toLowerCase() + method.slice(1) + "Action()";
    check(type, get, "a." + get + ".toString()", setup);
    check(
      type,
      `on${method}(${act})`,
      `a.on${method}(${act}.${action}).${get}.toString()`,
      setup
    );
  }
  check(
    type,
    `replaceWith(${enc ? "byte[]" : str})`,
    enc
      ? "a.replaceWith(new byte[]{(byte)33}).replacement()[0]"
      : 'a.replaceWith("!").replacement()',
    setup
  );
  for (const m of ["average", "max"]) {
    const method = m + (enc ? "BytesPerChar()" : "CharsPerByte()");
    check(type, method, `(int)(a.${method}*10)`, setup);
  }
  if (enc) {
    check(type, "canEncode(char)", "a.canEncode('q')", setup);
    check(type, "canEncode(java.lang.CharSequence)", 'a.canEncode("🌱")', setup);
  } else {
    check(type, "isAutoDetecting()", "a.isAutoDetecting()", setup);
  }
}
