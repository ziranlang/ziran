import fs from "node:fs";
import type { Case } from "./cases.ts";

export const printing: Case[] = [];
const prefix = "javax.print.attribute.",
  pkg = prefix + "standard.";
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);

function probe(api: string, setup: string, expression: string) {
  if (inventory.has(api)) {
    printing.push({
      api,
      id: "printing-" + api,
      section: "",
      batch: true,
      setup,
      expression
    });
  }
}

const enums = new Map<string, string>();
for (const row of fs
  .readFileSync(new URL("./descriptors.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  const [kind, field] = row.split("\t");
  if (kind !== "PrintEnum") {
    continue;
  }
  const owner = field
    .substring(0, field.lastIndexOf("."))
    .replace(/\.Media(Name|SizeName|Tray)$/, ".Media");
  enums.set(owner, field);
}

function category(owner: string, setup: string) {
  probe(owner + ".getCategory()", setup, `a.getCategory()==${owner}.class`);
  probe(owner + ".getName()", setup, "a.getName()");
}

for (const [owner, field] of enums) {
  category(owner, `var a=${field};`);
}
const numbers =
  "Copies JobImpressions JobImpressionsCompleted JobKOctets JobKOctetsProcessed JobMediaSheets JobMediaSheetsCompleted JobPriority JobPrioritySupported NumberOfDocuments NumberOfInterveningJobs NumberUp PagesPerMinute PagesPerMinuteColor QueuedJobCount".split(
    " "
  );
const strings =
  "DocumentName JobMessageFromOperator JobName JobOriginatingUserName OutputDeviceAssigned PrinterInfo PrinterLocation PrinterMakeAndModel PrinterMessageFromOperator PrinterName RequestingUserName".split(
    " "
  );
const ranges =
  "CopiesSupported JobImpressionsSupported JobKOctetsSupported JobMediaSheetsSupported NumberUpSupported PageRanges".split(
    " "
  );
for (const name of [...numbers, ...strings, ...ranges]) {
  const owner = pkg + name;
  const text = strings.includes(name),
    range = ranges.includes(name);
  const make = (n: number) =>
    `new ${owner}(${text ? `"Imprimé ${n}",java.util.Locale.FRANCE` : range ? `3,${n}` : n})`;
  const setup = `var a=${make(17)};`;
  category(owner, setup);
  const params = text ? "java.lang.String,java.util.Locale" : range ? "int,int" : "int";
  probe(
    `${owner}.${name}(${params})`,
    setup,
    range
      ? "a.toString()"
      : text
        ? 'a.getValue()+"/"+a.getLocale().getCountry()'
        : "a.getValue()"
  );
  probe(
    owner + ".equals(java.lang.Object)",
    setup,
    `a.equals(${make(17)})+"/"+a.equals(${make(18)})`
  );
  if (range) {
    probe(`${owner}.${name}(int)`, `var a=new ${owner}(11);`, "a.toString()");
  }
}
for (const [type, value] of [
  ["IntegerSyntax", "new " + pkg + "Copies(12)"],
  ["TextSyntax", "new " + pkg + 'JobName("rapport",java.util.Locale.FRENCH)'],
  ["SetOfIntegerSyntax", "new " + pkg + "PageRanges(3,11)"]
]) {
  const setup = `var a=${value};`;
  for (const f of ["getValue", "toString", "hashCode"]) {
    probe(prefix + type + "." + f + "()", setup, "a." + f + "()");
  }
  probe(prefix + type + ".getLocale()", setup, "a.getLocale().getLanguage()");
}
for (const [member, expr] of [
  ["contains(int)", 'a.contains(3)+"/"+a.contains(12)'],
  ["contains(javax.print.attribute.IntegerSyntax)", `a.contains(new ${pkg}Copies(8))`],
  ["getMembers()", "a.getMembers()[0][1]"],
  ["next(int)", 'a.next(1)+"/"+a.next(7)+"/"+a.next(11)']
]) {
  probe(
    prefix + "SetOfIntegerSyntax." + member,
    `var a=new ${pkg}PageRanges(3,11);`,
    expr
  );
}
const copies = `new ${pkg}Copies(7)`,
  cls = pkg + "Copies.class";
for (const type of ["HashAttributeSet", "AttributeSet"]) {
  const setup = `${prefix + type} a=new ${prefix}HashAttributeSet(${copies});`;
  for (const [member, expr, action] of [
    [
      "add(javax.print.attribute.Attribute)",
      `a.add(${copies})+"/"+a.add(new ${pkg}Copies(8))+"/"+a.size()`
    ],
    [
      "addAll(javax.print.attribute.AttributeSet)",
      `a.addAll(new ${prefix}HashAttributeSet(new ${pkg}JobPriority(7)))+"/"+a.size()`
    ],
    ["containsKey(java.lang.Class)", `a.containsKey(${cls})`],
    ["containsValue(javax.print.attribute.Attribute)", `a.containsValue(${copies})`],
    ["equals(java.lang.Object)", `a.equals(new ${prefix}HashAttributeSet(${copies}))`],
    ["get(java.lang.Class)", `a.get(${cls}).getName()`],
    ["size()", "a.size()"],
    ["isEmpty()", "a.isEmpty()"],
    ["clear()", "a.isEmpty()", "a.clear();"],
    ["hashCode()", "a.hashCode()"],
    ["toArray()", "a.toArray()[0].getName()"],
    ["remove(java.lang.Class)", `a.remove(${cls})+"/"+a.isEmpty()`],
    ["remove(javax.print.attribute.Attribute)", `a.remove(${copies})+"/"+a.isEmpty()`]
  ]) {
    probe(prefix + type + "." + member, setup + (action ?? ""), expr);
  }
}
for (const [type, value] of [
  ["", copies],
  ["Doc", pkg + "Chromaticity.COLOR"],
  ["PrintJob", copies],
  ["PrintRequest", copies],
  ["PrintService", pkg + "PrinterState.IDLE"]
]) {
  const name = `Hash${type}AttributeSet`,
    owner = prefix + name;
  for (const [signature, args] of [
    ["", ""],
    [prefix + type + "Attribute", value],
    [prefix + type + "AttributeSet", `new ${owner}(${value})`]
  ]) {
    probe(
      `${owner}.${name}(${signature})`,
      `var a=new ${owner}(${args});`,
      args ? "a.toArray()[0].getName()" : "a.isEmpty()"
    );
  }
}
