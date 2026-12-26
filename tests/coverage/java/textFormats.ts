import type { Case } from "./cases.ts";
export const textFormats: Case[] = [];
const pkg = "java.text.";
const str = "java.lang.String";
const obj = "java.lang.Object";
const locale = "java.util.Locale";
function group(name: string, init: string) {
  return (sig: string, expression: string, before = "") => {
    const api = pkg + name + "." + sig;
    textFormats.push({
      api,
      id: "text-format-" + api,
      section: "",
      setup: init + before,
      expression,
      batch: true
    });
  };
}
const sci = "StringCharacterIterator";
const range = `new ${pkg + sci}("abÇdéz",1,5,2)`;
for (const kind of [sci, "CharacterIterator"]) {
  const a = group(kind, `${pkg + kind} a=${range};`);
  for (const key of ["first", "last", "current", "next", "previous"])
    a(key + "()", `(int)a.${key}()`);
  a("setIndex(int)", "(int)a.setIndex(5)");
  for (const key of ["getBeginIndex", "getEndIndex", "getIndex"])
    a(key + "()", `a.${key}()`);
  a("clone()", "!a.equals(b)", "var b=a.clone();a.next();");
  if (kind === sci) {
    a("equals(java.lang.Object)", `a.equals(${range})`);
    a("hashCode()", "a.hashCode()");
    a(
      "setText(java.lang.String)",
      'a.getIndex()+"/"+a.getEndIndex()',
      'a.setText("short");'
    );
  }
}
for (const [type, args] of [
  ["", ""],
  [",int", ",2"],
  [",int,int,int", ",1,5,3"]
])
  group(sci, "")(
    `${sci}(${str}${type})`,
    `(int)new ${pkg + sci}("abcdef"${args}).current()`
  );
for (const name of ["FieldPosition", "ParsePosition"]) {
  const field = name === "FieldPosition";
  const call = `new ${pkg + name}(3)`;
  const a = group(name, `var a=${call};`);
  const setup = field
    ? "a.setBeginIndex(6);a.setEndIndex(12);"
    : "a.setIndex(8);a.setErrorIndex(7);";
  a(name + "(int)", field ? "a.getField()" : "a.getIndex()");
  a("hashCode()", "a.hashCode()", setup);
  a(`equals(${obj})`, `!a.equals(${call})`, setup);
  a("toString()", "a.toString()", setup);
  for (const key of field ? ["BeginIndex", "EndIndex"] : ["Index", "ErrorIndex"])
    for (const sig of [`set${key}(int)`, `get${key}()`]) a(sig, `a.get${key}()`, setup);
  if (field) {
    const attr = "java.text.NumberFormat.Field.INTEGER";
    for (const [sig, arg] of [
      ["", ""],
      [",int", ",4"]
    ])
      a(
        `FieldPosition(java.text.Format.Field${sig})`,
        `new java.text.FieldPosition(${attr}${arg}).getField()`
      );
    a(
      "getFieldAttribute()",
      `new java.text.FieldPosition(${attr}).getFieldAttribute()==${attr}`
    );
    a("getField()", "a.getField()");
  }
}
const sym = "DecimalFormatSymbols";
const symbols = pkg + sym;
const us = `new ${symbols}(${locale}.US)`;
const test = group(sym, `var a=${us};`);
test(`${sym}()`, `(int)new ${symbols}().getZeroDigit()`);
test(`${sym}(${locale})`, "a.getCurrencySymbol()");
test("getInstance()", `(int)${symbols}.getInstance().getDigit()`);
test(
  `getInstance(${locale})`,
  `(int)${symbols}.getInstance(${locale}.GERMANY).getDecimalSeparator()`
);
test("clone()", "!a.equals(b)", `var b=a.clone();a.setNaN("missing");`);
test(`equals(${obj})`, `a.equals(${us})`);
for (const name of "ZeroDigit GroupingSeparator DecimalSeparator PerMill Percent Digit PatternSeparator MinusSign MonetaryDecimalSeparator MonetaryGroupingSeparator Infinity NaN ExponentSeparator CurrencySymbol InternationalCurrencySymbol".split(
  " "
)) {
  const chars =
    "Infinity NaN ExponentSeparator CurrencySymbol InternationalCurrencySymbol"
      .split(" ")
      .includes(name);
  const read = `${chars ? "" : "(int)"}a.get${name}()`;
  test(`get${name}()`, read);
  test(
    `set${name}(${chars ? str : "char"})`,
    read,
    `a.set${name}(${chars ? '"ZZZ"' : "'X'"});`
  );
}
