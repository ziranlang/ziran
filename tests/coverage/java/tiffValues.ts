import type { Case } from "./cases.ts";
export const tiffValues: Case[] = [];
const t = "javax.imageio.plugins.tiff.TIFF",
  tag = t + "Tag",
  set = tag + "Set",
  field = t + "Field",
  dir = t + "Directory";
function group(owner: string, init: string, rows: string[][]) {
  for (const [sig, expression, op = ""] of rows) {
    const api = owner + "." + sig;
    tiffValues.push({
      id: "tiff-values-" + api,
      api,
      batch: true,
      section: "",
      setup: init + op,
      expression
    });
  }
}
const a = `var a=new ${tag}("Width",256,24,1);`,
  b = `var b=new ${tag}("Height",257,24);`,
  tags = a + b + `var ts=new ${set}(java.util.List.of(a,b));`,
  pointer = tags + `var p=new ${tag}("Child",500,ts);`;
group(tag, a + b, [
  ["TIFFTag(java.lang.String,int,int)", "b.getCount()"],
  ["TIFFTag(java.lang.String,int,int,int)", "a.getCount()"],
  ["getName()", "a.getName()"],
  ["getNumber()", "a.getNumber()"],
  ["getDataTypes()", "a.getDataTypes()"],
  ["getCount()", "a.getCount()"],
  ["isDataTypeOK(int)", "a.isDataTypeOK(3)&&!a.isDataTypeOK(1)"],
  ["getNamedValues()", "a.getNamedValues()==null"],
  ["getValueName(int)", "a.getValueName(0)==null"],
  ["hasValueNames()", "a.hasValueNames()"]
]);
group(tag, pointer, [
  [`TIFFTag(java.lang.String,int,${set})`, "p.getDataTypes()"],
  ["getTagSet()", "p.getTagSet()==ts"],
  ["isIFDPointer()", "p.isIFDPointer()"]
]);
group(set, tags, [
  ["TIFFTagSet(java.util.List)", "ts.getTag(256)==a"],
  ["getTag(int)", "ts.getTag(257).getName()"],
  ["getTag(java.lang.String)", 'ts.getTag("Width").getNumber()']
]);
const fields =
  pointer +
  `${set}[] sets={ts};var d=new ${dir}(sets,p);var f=new ${field}(a,320);var g=new ${field}(b,75000);d.addTIFFField(g);d.addTIFFField(f);`;
group(dir, fields, [
  [`TIFFDirectory(${set}[],${tag})`, "d.getTagSets()[0]==ts"],
  ["getTagSets()", "d.getTagSets().length"],
  ["getParentTag()", "d.getParentTag()==p"],
  ["getTag(int)", "d.getTag(256).getName()"],
  ["getNumTIFFFields()", "d.getNumTIFFFields()"],
  ["containsTIFFField(int)", "d.containsTIFFField(256)&&!d.containsTIFFField(258)"],
  ["getTIFFField(int)", "d.getTIFFField(257).getAsLong(0)"],
  ["getTIFFFields()", "d.getTIFFFields()[0].getTagNumber()"],
  ["removeTIFFField(int)", "d.getNumTIFFFields()", "d.removeTIFFField(257);"],
  ["removeTIFFFields()", "d.getNumTIFFFields()", "d.removeTIFFFields();"],
  [
    `addTIFFField(${field})`,
    "d.getTIFFField(256).getAsInt(0)",
    `d.addTIFFField(new ${field}(a,440));`
  ],
  [
    `addTagSet(${set})`,
    "d.getTagSets().length",
    "d.removeTagSet(ts);d.addTagSet(ts);d.addTagSet(ts);"
  ],
  [`removeTagSet(${set})`, "d.getTag(256)==null", "d.removeTagSet(ts);"]
]);
group(field, fields, [
  [`TIFFField(${tag},long)`, "g.getType()"],
  [`TIFFField(${tag},int,int)`, `new ${field}(a,3,1).getAsInt(0)`],
  [`TIFFField(${tag},int,long,${dir})`, `new ${field}(p,13,40L,d).getAsLong(0)`],
  ["getTag()", "f.getTag()==a"],
  ["getTagNumber()", "g.getTagNumber()"],
  ["getType()", "f.getType()"],
  ["getCount()", "f.getCount()"],
  ["getData()", "g.getData()==g.getAsLongs()"],
  ["getDirectory()", `new ${field}(p,13,40L,d).getDirectory()==d`],
  ["hasDirectory()", `new ${field}(p,13,40L,d).hasDirectory()`],
  ["isIntegral()", "g.isIntegral()"],
  ["getAsInt(int)", "f.getAsInt(0)"],
  ["getAsLong(int)", "g.getAsLong(0)"],
  ["getAsDouble(int)", "(int)f.getAsDouble(0)"],
  ["getAsFloat(int)", "(int)g.getAsFloat(0)"],
  ["getAsLongs()", "g.getAsLongs()[0]"],
  ["getAsChars()", "(int)f.getAsChars()[0]"],
  ["getValueAsString(int)", "g.getValueAsString(0)"]
]);
for (const [typ, k, method, values] of [
  ["byte", 1, "Bytes", "-1,7"],
  ["short", 8, "Shorts", "-4,8"],
  ["int", 9, "Ints", "-33,55"],
  ["float", 11, "Floats", "1.5f,3.5f"],
  ["double", 12, "Doubles", "1.5,3.5"],
  ["String", 2, "String", '"near","far"']
]) {
  const init = `var a=new ${tag}("Sample",300,${1 << Number(k)});${typ}[] data={${values}};var f=new ${field}(a,${k},2,data);`;
  if (typ === "byte")
    group(field, init, [
      [`TIFFField(${tag},int,int,java.lang.Object)`, "f.getAsInt(0)"]
    ]);
  group(field, init, [
    typ === "String"
      ? ["getAsString(int)", "f.getAsString(1)"]
      : [`getAs${method}()`, `(int)f.getAs${method}()[0]`]
  ]);
}
