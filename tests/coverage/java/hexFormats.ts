import type { Case } from "./cases.ts";

export const hexFormats: Case[] = [];
const owner = "java.util.HexFormat",
  str = "java.lang.String",
  seq = "java.lang.CharSequence",
  app = "java.lang.Appendable";
const init = `var h=${owner}.ofDelimiter(":").withPrefix("<").withSuffix(">").withUpperCase();`,
  data = init + "byte[] a=new byte[]{(byte)7,(byte)-124,(byte)92,(byte)-1};";

function check(sig: string, expression: string, setup = init) {
  const api = owner + "." + sig;
  hexFormats.push({
    api,
    id: "hex-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

check("of()", `${owner}.of().toHexDigits(65535)`, "");
check(`ofDelimiter(${str})`, `${owner}.ofDelimiter("/").formatHex(a)`, data);
for (const m of ["prefix", "suffix", "delimiter", "isUpperCase"]) {
  check(m + "()", `h.${m}()`);
}
for (const m of ["Prefix", "Suffix", "Delimiter"]) {
  check(`with${m}(${str})`, `h.with${m}("!").formatHex(a)+h.formatHex(a)`, data);
}
for (const m of ["Upper", "Lower"]) {
  check(`with${m}Case()`, `h.withLowerCase().with${m}Case().formatHex(a)`, data);
}
check("equals(java.lang.Object)", "h.equals(h.withLowerCase().withUpperCase())");
for (const [type, x] of [
  ["byte", "(byte)-43"],
  ["char", "'Q'"],
  ["short", "(short)-7"],
  ["int", "-53"]
]) {
  check(`toHexDigits(${type})`, `h.toHexDigits(${x})`);
}
check("toHexDigits(long,int)", "h.toHexDigits(-10,13)");
for (const m of ["Low", "High"]) {
  check(`to${m}HexDigit(int)`, `(int)h.to${m}HexDigit(0x4e)`);
}
check(
  `toHexDigits(${app},byte)`,
  "out.toString()",
  init + 'var out=new StringBuilder("=");h.toHexDigits(out,(byte)-16);'
);
for (const range of [false, true]) {
  const extra = range ? ",int,int" : "",
    args = range ? ",1,3" : "";
  check(`formatHex(byte[]${extra})`, `h.formatHex(a${args})`, data);
  check(
    `formatHex(${app},byte[]${extra})`,
    "out.toString()",
    data + `var out=new StringBuilder("=");h.formatHex(out,a${args});`
  );
  const src = range ? '"x<ae>:<57>y",1,10' : '"<ae>:<57>"';
  check(
    `parseHex(${seq}${extra})`,
    'b[0]+"/"+b[1]',
    init + `var b=h.parseHex(${src});`
  );
  for (const m of ["fromHexDigits", "fromHexDigitsToLong"]) {
    check(
      `${m}(${seq}${extra})`,
      `${owner}.${m}(${range ? '"xFF0B1y",1,6' : '"ab17Ce"'})`,
      ""
    );
  }
}
check(
  "parseHex(char[],int,int)",
  'b[0]+"/"+b[1]',
  `var b=${owner}.of().parseHex(new char[]{'x','0','1','d','e','y'},1,5);`
);
check("isHexDigit(int)", `${owner}.isHexDigit('f') && !${owner}.isHexDigit('g')`, "");
check("fromHexDigit(int)", `${owner}.fromHexDigit('B')`, "");
