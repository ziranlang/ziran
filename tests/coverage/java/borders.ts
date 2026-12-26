import type { Case } from "./cases.ts";
export const borders: Case[] = [];
const pkg = "javax.swing.border.";
const factory = "javax.swing.BorderFactory";
const setup =
  "var p=new javax.swing.JPanel();var c=new java.awt.Color(47,83,104);p.setBackground(c);var d=new java.awt.Color(85,92,10);var e=new java.awt.Color(200,100,80);var f=new java.awt.Color(50,25,10);var i=new java.awt.Insets(2,3,4,5);var line=new javax.swing.border.LineBorder(c,3);var pad=new javax.swing.border.EmptyBorder(i);";
function add(owner: string, sig: string, steps: string, expression: string) {
  const api =
    owner +
    "." +
    sig
      .replace(/\b(Color|Insets|Component|BasicStroke|Paint|Font)\b/g, "java.awt.$1")
      .replace(/\bBorder\b/g, pkg + "Border")
      .replace(/\bString\b/g, "java.lang.String");
  borders.push({
    id: "border-" + api,
    section: "",
    api,
    setup: setup + steps,
    expression,
    batch: true
  });
}
const insets = "a.getBorderInsets(p).toString()";
function pair(kind: string, sig: string, args: string, observe = insets) {
  const name = kind + "Border";
  add(pkg + name, `${name}(${sig})`, `var a=new ${pkg + name}(${args});`, observe);
  add(
    factory,
    `create${name}(${sig})`,
    `var a=${factory}.create${name}(${args});`,
    kind === "Etched" || kind.endsWith("Bevel") ? insets : observe
  );
}
function member(kind: string, init: string) {
  const name = pkg + kind + "Border";
  return (sig: string, expression: string, steps = "") =>
    add(name, sig, `var a=new ${name}(${init});` + steps, expression);
}
for (const [kind, arg] of Object.entries({
  Line: "c,3,true",
  Compound: "line,pad",
  Bevel: "1",
  SoftBevel: "0",
  Etched: "0",
  Empty: "2,3,4,5",
  Matte: "2,3,4,5,c",
  Stroke: "new java.awt.BasicStroke(2.25f)"
})) {
  const test = member(kind, arg);
  test(
    "getBorderInsets(Component,Insets)",
    '(a.getBorderInsets(p,i)==i)+"/"+i.toString()'
  );
  if (kind !== "Stroke") test("isBorderOpaque()", "a.isBorderOpaque()");
}
for (const [sig, args] of [
  ["Color", "c"],
  ["Color,int", "c,4"],
  ["Color,int,boolean", "c,2,true"]
])
  pair("Line", sig, args, 'a.isBorderOpaque()+"/"+a.getBorderInsets(p).left');
for (const method of ["getLineColor", "getThickness", "getRoundedCorners"])
  member("Line", "c,3,true")(
    method + "()",
    `a.${method}()` + (method === "getLineColor" ? "==c" : "")
  );
pair("Compound", "", "");
pair("Compound", "Border,Border", "line,pad");
add(
  factory,
  "createEmptyBorder()",
  "var a=javax.swing.BorderFactory.createEmptyBorder();",
  insets
);
pair("Empty", "int,int,int,int", "2,3,4,5");
add(
  pkg + "EmptyBorder",
  "EmptyBorder(Insets)",
  "var a=new javax.swing.border.EmptyBorder(i);i.left=77;",
  insets
);
member("Empty", "i")("getBorderInsets()", "a.getBorderInsets().toString()");
for (const [key, v] of [
  ["Inside", "pad"],
  ["Outside", "line"]
])
  member("Compound", "line,pad")(`get${key}Border()`, `a.get${key}Border()==${v}`);
for (const [sig, args] of [
  ["", ""],
  ["int", "0"],
  ["Color,Color", "c,d"],
  ["int,Color,Color", "0,c,d"]
])
  pair("Etched", sig, args, "a.getEtchType()");
member("Etched", "0")("getEtchType()", "a.getEtchType()");
for (const kind of ["Bevel", "SoftBevel"]) {
  for (const [sig, args] of [
    ["int", "0"],
    ["int,Color,Color", "1,c,d"],
    ["int,Color,Color,Color,Color", "0,c,d,e,f"]
  ])
    pair(
      kind,
      sig,
      args,
      sig === "int"
        ? insets
        : 'a.getHighlightOuterColor().getRGB()+"/"+a.getShadowInnerColor().getRGB()'
    );
  for (const direction of ["Lowered", "Raised"])
    add(
      factory,
      `create${direction}${kind}Border()`,
      `var a=${factory}.create${direction}${kind}Border();`,
      insets
    );
}
member("Bevel", "1")("getBevelType()", "a.getBevelType()");
for (const k of ["Highlight", "Shadow"])
  for (const side of ["", "Outer", "Inner"]) {
    const kind = side ? "Bevel" : "Etched";
    const method = `get${k}${side}Color`;
    member(kind, side ? "0,c,d,e,f" : "c,d")(method + "()", `a.${method}().getRGB()`);
    member(kind, "0")(method + "(Component)", `a.${method}(p).getRGB()`);
  }
pair("Matte", "int,int,int,int,Color", "2,3,4,5,c");
const matte = member("Matte", "i,c");
matte("MatteBorder(Insets,Color)", insets);
matte("getMatteColor()", "a.getMatteColor()==c");
matte("getTileIcon()", "a.getTileIcon()==null");
matte("getBorderInsets()", "a.getBorderInsets().toString()");
const stroke = "new java.awt.BasicStroke(3.5f)";
pair("Stroke", "BasicStroke", stroke);
pair("Stroke", "BasicStroke,Paint", stroke + ",c");
member("Stroke", stroke + ",c")("getPaint()", "a.getPaint()==c");
member("Stroke", stroke)("getStroke()", "(int)(a.getStroke().getLineWidth()*10)");
const font = 'new java.awt.Font("Dialog",1,17)';
for (const [sig, args] of [
  ["String", '"Title"'],
  ["Border", "line"],
  ["Border,String", 'pad,"Heading"'],
  ["Border,String,int,int", 'line,"Title",2,3'],
  ["Border,String,int,int,Font", `pad,"Title",4,2,${font}`],
  ["Border,String,int,int,Font,Color", `pad,"Title",1,2,${font},c`]
])
  pair(
    "Titled",
    sig,
    args,
    'a.getTitle()+"/"+a.getTitlePosition()+"/"+a.getTitleJustification()'
  );
const title = member("Titled", 'line,"Before"');
title("isBorderOpaque()", "a.isBorderOpaque()");
for (const [key, type, arg, expr] of [
  ["Title", "String", '"After"', ""],
  ["TitleJustification", "int", "3", ""],
  ["TitlePosition", "int", "6", ""],
  ["TitleColor", "Color", "d", "==d"],
  ["TitleFont", "Font", font, ".getSize()"],
  ["Border", "Border", "pad", "==pad"]
])
  for (const sig of [`set${key}(${type})`, `get${key}()`])
    title(sig, `a.get${key}()${expr}`, `a.set${key}(${arg});`);
for (const [sig, expr] of [
  ["getBorderInsets(Component)", insets],
  ["isBorderOpaque()", "a.isBorderOpaque()"]
])
  add(pkg + "Border", sig, "javax.swing.border.Border a=line;", expr);
for (const [sig, expr] of [
  ["setBorder(Border)", "p.getInsets().left"],
  ["getBorder()", "p.getBorder()==pad"],
  ["getInsets()", "p.getInsets().toString()"],
  ["getInsets(Insets)", '(p.getInsets(i)==i)+"/"+i.left']
])
  add("javax.swing.JComponent", sig, "p.setBorder(pad);", expr);
