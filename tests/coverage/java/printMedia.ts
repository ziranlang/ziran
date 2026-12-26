import type { Case } from "./cases.ts";

export const printMedia: Case[] = [];
const q = "javax.print.attribute.",
  pkg = q + "standard.",
  obj = "java.lang.Object",
  str = "java.lang.String",
  uri = "java.net.URI",
  date = "java.util.Date",
  area = pkg + "MediaPrintableArea",
  size = pkg + "MediaSize",
  res = pkg + "PrinterResolution",
  name = pkg + "MediaSizeName",
  a = `var a=new ${area}(3,4,185,230,1000);`,
  b = `var a=new ${size}(100,180,1000);`,
  r = `var a=new ${res}(300,600,100);`;

function check(owner: string, sig: string, setup: string, expression: string) {
  const api = owner + "." + sig;
  printMedia.push({
    api,
    id: "print-media-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

function category(owner: string, pre: string) {
  check(owner, "getName()", pre, "a.getName()");
  check(owner, "getCategory()", pre, `a.getCategory()==${owner}.class`);
}

function equal(owner: string, pre: string, other: string) {
  check(owner, `equals(${obj})`, pre, `a.equals(${other})+"/"+a.equals("other")`);
}

for (const [type, classes] of [
  [
    uri,
    ["Destination", "PrinterMoreInfo", "PrinterMoreInfoManufacturer", "PrinterURI"]
  ],
  [
    date,
    [
      "DateTimeAtCompleted",
      "DateTimeAtCreation",
      "DateTimeAtProcessing",
      "JobHoldUntil"
    ]
  ]
] as const) {
  const v =
    type === date
      ? "new java.util.Date(3210)"
      : 'java.net.URI.create("file:/print/job")';
  for (const k of classes) {
    const owner = pkg + k,
      ctor = `new ${owner}(${v})`,
      pre = `var a=${ctor};`;
    category(owner, pre);
    equal(owner, pre, ctor);
    check(
      owner,
      `${k}(${type})`,
      pre,
      type === date ? "a.getValue().getTime()" : "a.getURI().getPath()"
    );
  }
  const syntax = q + (type === date ? "DateTimeSyntax" : "URISyntax"),
    ctor = `new ${pkg + classes[0]}(${v})`,
    pre = `${syntax} a=${ctor};`;
  equal(syntax, pre, ctor);
  if (type === date) {
    check(
      syntax,
      "getValue()",
      pre + "var d=a.getValue();d.setTime(17);",
      "a.getValue().getTime()"
    );
    check(syntax, "hashCode()", pre, "a.hashCode()");
  } else {
    check(syntax, "getURI()", pre, "a.getURI().getScheme()");
    check(syntax, "toString()", pre, "a.toString()");
  }
}
for (const [owner, pre, ctor] of [
  [area, a, `new ${area}(3,4,185,230,1000)`],
  [size, b, `new ${size}(100,180,1000)`],
  [res, r, `new ${res}(300,600,100)`]
]) {
  category(owner, pre);
  equal(owner, pre, ctor);
}
for (const [type, xy, xywh] of [
  ["float", "100.25f,180.5f", "3.25f,4.5f,185.75f,230.0f"],
  ["int", "100,180", "3,4,185,230"]
]) {
  check(
    area,
    `MediaPrintableArea(${type},${type},${type},${type},int)`,
    `var a=new ${area}(${xywh},1000);`,
    '(int)a.getX(1)+"/"+(int)a.getWidth(1)'
  );
  for (const flag of [false, true]) {
    check(
      size,
      `MediaSize(${type},${type},int${flag ? "," + name : ""})`,
      `var a=new ${size}(${xy},1000${flag ? "," + name + ".ISO_A4" : ""});`,
      '(int)a.getX(1)+"/"+(int)a.getY(1)+"/"+(a.getMediaSizeName()!=null)'
    );
  }
}
check(size, "getMediaSizeName()", b, "a.getMediaSizeName()==null");
check(res, "PrinterResolution(int,int,int)", r, "a.getFeedResolution(254)");
for (const op of ["X", "Y", "Width", "Height"]) {
  check(area, `get${op}(int)`, a, `(int)a.get${op}(1)`);
}
check(area, "getPrintableArea(int)", a, "(int)a.getPrintableArea(1)[3]");
const rs = q + "ResolutionSyntax",
  ss = q + "Size2DSyntax",
  rp = `${rs} a=new ${res}(300,600,100);`,
  sp = `${ss} a=new ${size}(100,180,1000);`;
for (const [owner, pre] of [
  [rs, rp],
  [ss, sp],
  [area, a]
]) {
  check(owner, "hashCode()", pre, "a.hashCode()");
  check(owner, "toString()", pre, "a.toString()");
  check(
    owner,
    `toString(int,${str})`,
    pre,
    owner === rs ? 'a.toString(100,"dpi")' : 'a.toString(1000,"mm")'
  );
}
equal(rs, rp, `new ${res}(300,600,100)`);
equal(ss, sp, `new ${size}(100,180,1000)`);
check(ss, "getSize(int)", sp, "(int)a.getSize(1)[1]");
check(rs, "getResolution(int)", rp, "a.getResolution(254)[1]");
check(rs, `lessThanOrEquals(${rs})`, rp, `a.lessThanOrEquals(new ${res}(600,600,100))`);
for (const k of ["CrossFeed", "Feed"]) {
  check(rs, `get${k}Resolution(int)`, rp, `a.get${k}Resolution(254)`);
}
for (const [type, k, v] of [
  ["IntegerSyntax", "Copies", "4"],
  ["TextSyntax", "JobName", '"abc",java.util.Locale.FRANCE'],
  ["SetOfIntegerSyntax", "PageRanges", "1,4"]
]) {
  const ctor = `new ${pkg + k}(${v})`;
  equal(q + type, `${q + type} a=${ctor};`, ctor);
}
const dialog = pkg + "DialogOwner";
category(dialog, `var a=new ${dialog}();`);
for (const [sig, v] of [
  ["", ""],
  ["java.awt.Window", "null"]
]) {
  check(
    dialog,
    `DialogOwner(${sig})`,
    `var a=new ${dialog}(${v});`,
    "a.getOwner()==null"
  );
}
check(dialog, "getOwner()", `var a=new ${dialog}();`, "a.getOwner()==null");
for (const [kind, val] of [
  ["", "Copies(3)"],
  ["Doc", 'DocumentName("doc",java.util.Locale.FRANCE)'],
  ["PrintJob", "JobImpressions(5)"],
  ["PrintRequest", "Copies(3)"],
  ["PrintService", "QueuedJobCount(2)"]
]) {
  const owner = q + kind + "AttributeSet",
    impl = q + "Hash" + kind + "AttributeSet",
    value = "new " + pkg + val,
    init = `${owner} a=new ${impl}();`;
  check(
    impl,
    `Hash${kind}AttributeSet(${q + kind}Attribute[])`,
    `var a=new ${impl}(new ${q + kind}Attribute[]{${value}});`,
    "a.toArray()[0].getName()"
  );
  if (kind) {
    check(owner, `add(${q}Attribute)`, init, `a.add(${value})+"/"+a.size()`);
    check(
      owner,
      `addAll(${q}AttributeSet)`,
      init,
      `a.addAll(new ${impl}(${value}))+"/"+a.size()`
    );
  }
  for (const fn of ["unmodifiableView", "synchronizedView"]) {
    check(
      q + "AttributeSetUtilities",
      `${fn}(${owner})`,
      init + `var view=${q}AttributeSetUtilities.${fn}(a);a.add(${value});`,
      'view.size()+"/"+view.toArray()[0].getName()'
    );
  }
}
for (const [k, vals] of [
  ["PageRanges", "new int[][]{{8,10},{1,4},{4,6}}"],
  ["NumberUpSupported", "new int[][]{{8,10},{1,4},{4,6}}"]
]) {
  check(
    pkg + k,
    `${k}(int[][])`,
    `var a=new ${pkg + k}(${vals});`,
    'a.toString()+"/"+a.next(6)+"/"+a.contains(7)'
  );
}
check(
  pkg + "PageRanges",
  `PageRanges(${str})`,
  `var a=new ${pkg}PageRanges("4-6,1-3,10");`,
  'a.toString()+"/"+a.getMembers().length'
);
