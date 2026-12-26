import type { Case } from "./cases.ts";

export const attributedText: Case[] = [];
const p = "java.text.",
  ann = p + "Annotation",
  it = p + "AttributedCharacterIterator",
  key = it + ".Attribute",
  str = p + "AttributedString",
  lang = key + ".LANGUAGE",
  reading = key + ".READING",
  obj = "java.lang.Object",
  jstr = "java.lang.String",
  map = "java.util.Map",
  set = "java.util.Set";

function add(owner: string, sig: string, expression: string, setup = "") {
  const api = owner + "." + sig;
  attributedText.push({
    api,
    id: "attributed-text-" + api,
    batch: true,
    section: "",
    expression,
    setup
  });
}

const a = `new ${ann}("kana")`,
  init = `var s=new ${str}("abcdef");`,
  spans = init + `s.addAttribute(${lang},"en",1,5);s.addAttribute(${reading},"x",2,4);`,
  cursor = spans + "var i=s.getIterator();i.setIndex(3);";
add(ann, `Annotation(${obj})`, `new ${ann}(null).getValue()==null`);
add(ann, "getValue()", a + ".getValue()");
add(ann, "toString()", a + ".toString()");
add(str, `AttributedString(${jstr})`, "s.getIterator().getEndIndex()", init);
add(
  str,
  `AttributedString(${jstr},${map})`,
  `s.getIterator().getAttribute(${lang})`,
  `var s=new ${str}("text",${map}.of(${lang},"de"));`
);
add(
  str,
  `AttributedString(${it})`,
  `copy.getRunLimit(${lang})`,
  cursor + `var copy=new ${str}(i).getIterator();copy.setIndex(1);`
);
for (const extra of [false, true]) {
  add(
    str,
    `AttributedString(${it},int,int${extra ? "," + key + "[]" : ""})`,
    `copy.getAttribute(${lang})+"/"+copy.getEndIndex()`,
    cursor + `var copy=new ${str}(i,1,4${extra ? ",null" : ""}).getIterator();`
  );
}
add(
  str,
  `addAttribute(${key},${obj})`,
  `s.getIterator().getAttribute(${lang})`,
  init + `s.addAttribute(${lang},"fr");`
);
add(
  str,
  `addAttribute(${key},${obj},int,int)`,
  `i.getAttribute(${lang})+"/"+i.getRunStart()`,
  spans + `s.addAttribute(${lang},"fr",3,5);var i=s.getIterator();i.setIndex(4);`
);
add(
  str,
  `addAttributes(${map},int,int)`,
  `i.getAttribute(${lang})+"/"+i.getRunLimit()`,
  init +
    `s.addAttributes(${map}.of(${lang},"es"),2,5);var i=s.getIterator();i.setIndex(2);`
);
add(str, "getIterator()", "s.getIterator().last()+0", init);
add(
  str,
  `getIterator(${key}[])`,
  "s.getIterator(null).getAllAttributeKeys().size()",
  spans
);
add(
  str,
  `getIterator(${key}[],int,int)`,
  `i.getAttribute(${lang})==null`,
  init + `s.addAttribute(${lang},${a},1,5);var i=s.getIterator(null,2,5);`
);
add(
  it,
  "getAllAttributeKeys()",
  `i.getAllAttributeKeys().contains(${reading})`,
  cursor
);
add(it, `getAttribute(${key})`, `i.getAttribute(${reading})`, cursor);
add(
  it,
  "getAttributes()",
  `i.getAttributes().get(${lang})+"/"+i.getAttributes().size()`,
  cursor
);
for (const m of ["getRunStart", "getRunLimit"]) {
  for (const [type, arg] of [
    ["", ""],
    [key, lang],
    [set, `${set}.of(${lang})`]
  ]) {
    add(it, `${m}(${type})`, `i.${m}(${arg})`, cursor);
  }
}
