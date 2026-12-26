import type { Case } from "./cases.ts";

export const printValues: Case[] = [];

function check(owner: string, sig: string, setup: string, expression: string) {
  const api = owner + "." + sig;
  printValues.push({
    api,
    id: "print-values-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const awt = "java.awt.",
  job = awt + "JobAttributes",
  page = awt + "PageAttributes",
  block = awt + "image.renderable.ParameterBlock",
  vector = "java.util.Vector",
  obj = "java.lang.Object",
  str = "java.lang.String";
for (const owner of [job, page]) {
  const isJob = owner === job,
    type = owner.slice(awt.length),
    start = `var x=new ${owner}();`,
    mutate = isJob ? "x.setCopies(5);" : "x.setPrinterResolution(360);",
    read = isJob ? "getCopies()" : "getPrinterResolution()[0]",
    other = `var y=new ${owner}();`;
  check(owner, type + "()", start, "x." + read);
  check(
    owner,
    `${type}(${owner})`,
    start + mutate + `var y=new ${owner}(x);`,
    "y." + read
  );
  check(owner, "clone()", start + mutate + "var y=x.clone();", "x.equals(y)");
  check(owner, `equals(${obj})`, start + mutate + other, "x.equals(y)");
  check(owner, `set(${owner})`, start + mutate + other + "y.set(x);", "y." + read);
  check(owner, "hashCode()", start + mutate, "x.hashCode()");
  check(owner, "toString()", start + mutate, "x.toString()");
  const options = isJob
    ? [
        ["DefaultSelection", "RANGE"],
        ["Destination", "FILE"],
        ["Dialog", "NONE"],
        ["MultipleDocumentHandling", "SEPARATE_DOCUMENTS_COLLATED_COPIES"],
        ["Sides", "TWO_SIDED_LONG_EDGE"]
      ]
    : [
        ["Color", "COLOR"],
        ["Media", "ISO_A5"],
        ["OrientationRequested", "LANDSCAPE"],
        ["Origin", "PRINTABLE"],
        ["PrintQuality", "DRAFT"]
      ];
  for (const [key, field] of options) {
    const kind = owner + "." + key + "Type",
      change = `x.set${key}(${kind}.${field});`,
      expr = `x.get${key}().toString()`;
    check(owner, `get${key}()`, start, expr);
    check(owner, `set${key}(${kind})`, start + change, expr);
    if (
      [
        "Sides",
        "MultipleDocumentHandling",
        "Media",
        "OrientationRequested",
        "PrintQuality"
      ].includes(key)
    ) {
      check(
        owner,
        `set${key}ToDefault()`,
        start + change + `x.set${key}ToDefault();`,
        expr
      );
    }
  }
}
const j = `var x=new ${job}();`,
  p = `var x=new ${page}();`;
for (const [key, arg] of [
  ["Copies", "9"],
  ["FromPage", "4"],
  ["ToPage", "6"],
  ["MinPage", "2"],
  ["MaxPage", "21"],
  ["FileName", '"sheet.prn"'],
  ["Printer", '"Desk"']
]) {
  const get = `x.get${key}()`;
  check(job, `get${key}()`, j, get);
  check(
    job,
    `set${key}(${arg.startsWith('"') ? str : "int"})`,
    j + `x.set${key}(${arg});`,
    get
  );
}
check(
  job,
  "setCopiesToDefault()",
  j + "x.setCopies(4);x.setCopiesToDefault();",
  "x.getCopies()"
);
check(
  job,
  "getPageRanges()",
  j + "x.setFromPage(3);x.setToPage(9);",
  "x.getPageRanges()[0][1]"
);
check(
  job,
  "setPageRanges(int[][])",
  j +
    "int[][] ranges=new int[][]{{2,4},{7,9}};x.setPageRanges(ranges);ranges[1][1]=10;",
  "x.getPageRanges()[1][1]"
);
for (const [key, arg] of [
  ["OrientationRequested", "4"],
  ["PrintQuality", "5"]
]) {
  check(page, `set${key}(int)`, p + `x.set${key}(${arg});`, `x.get${key}().toString()`);
}
check(
  page,
  "getPrinterResolution()",
  p + "var r=x.getPrinterResolution();r[0]=1;",
  "x.getPrinterResolution()[0]"
);
check(
  page,
  "setPrinterResolution(int)",
  p + "x.setPrinterResolution(150);",
  "x.getPrinterResolution()[1]"
);
check(
  page,
  "setPrinterResolution(int[])",
  p + "int[] r=new int[]{300,600,4};x.setPrinterResolution(r);r[1]=500;",
  "x.getPrinterResolution()[1]"
);
check(
  page,
  "setPrinterResolutionToDefault()",
  p + "x.setPrinterResolution(150);x.setPrinterResolutionToDefault();",
  "x.getPrinterResolution()[1]"
);
const pageFields = [
  "Color",
  "Media",
  "OrientationRequested",
  "Origin",
  "PrintQuality"
].map((k) => page + "." + k + "Type");
check(
  page,
  `PageAttributes(${pageFields.join(",")},int[])`,
  `var x=new ${page}(${pageFields.map((k, i) => k + "." + ["COLOR", "ISO_A4", "LANDSCAPE", "PHYSICAL", "HIGH"][i]).join(",")},new int[]{100,200,3});`,
  "x.toString()"
);
const empty = `var x=new ${block}();`,
  vec = `var v=new ${vector}<Object>();v.add("value");`,
  src = empty + 'x.addSource("source");',
  arg = empty + "x.add(3);";
check(block, "ParameterBlock()", empty, "x.getNumSources()");
check(
  block,
  `ParameterBlock(${vector})`,
  vec + `var x=new ${block}(v);`,
  "x.getSource(0)"
);
check(
  block,
  `ParameterBlock(${vector},${vector})`,
  vec + `var x=new ${block}(v,v);`,
  "x.getObjectParameter(0)"
);
for (const [type, val] of [
  ["Byte", "(byte)7"],
  ["Short", "(short)240"],
  ["Char", "'q'"],
  ["Int", "91"],
  ["Long", "9001L"],
  ["Float", "1.25f"],
  ["Double", "2.75"],
  ["Object", '"label"']
]) {
  const param = type === "Object" ? obj : type.toLowerCase(),
    get = `x.get${type}Parameter`,
    read = (i: number) => (type === "Char" ? `(int)${get}(${i})` : `${get}(${i})`);
  check(block, `add(${param})`, empty + `x.add(${val});`, read(0));
  check(block, `set(${param},int)`, empty + `x.set(${val},2);`, read(2));
  check(block, `get${type}Parameter(int)`, empty + `x.add(0).add(${val});`, read(1));
}
for (const [group, setup] of [
  ["Sources", src],
  ["Parameters", arg]
]) {
  check(block, `get${group}()`, setup, `x.get${group}().size()`);
  check(block, `getNum${group}()`, setup, `x.getNum${group}()`);
  check(block, `remove${group}()`, setup + `x.remove${group}();`, `x.getNum${group}()`);
  check(
    block,
    `set${group}(${vector})`,
    empty + vec + `x.set${group}(v);v.add("next");`,
    `x.getNum${group}()`
  );
}
check(block, `addSource(${obj})`, src, "x.getSource(0)");
check(
  block,
  `setSource(${obj},int)`,
  src + 'x.setSource("last",3);',
  "x.getNumSources()"
);
check(block, "getSource(int)", src, "x.getSource(0)");
for (const op of ["clone", "shallowClone"]) {
  check(block, op + "()", arg + `var y=x.${op}();`, "y!=x");
}
