import type { Case } from "./cases.ts";

export const awtLayouts: Case[] = [];
const pkg = "java.awt.",
  pr = pkg + "print.",
  paper = pr + "Paper",
  format = pr + "PageFormat",
  printable = pr + "Printable",
  pageable = pr + "Pageable",
  book = pr + "Book";

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    awtLayouts.push({
      api,
      id: "awt-layout-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sheet = `var a=new ${paper}();a.setSize(420,650);a.setImageableArea(13,27,301,504);`;
const page = sheet + `var f=new ${format}();f.setPaper(a);`;
const dims = [
  "Width",
  "Height",
  "ImageableX",
  "ImageableY",
  "ImageableWidth",
  "ImageableHeight"
];
const measure = (v: string) => dims.map((d) => `(int)${v}.get${d}()`).join('+"/"+');
{
  const check = family(paper, sheet);
  check("Paper()", measure("a"), "", `var a=new ${paper}();`);
  for (const d of dims) {
    check(`get${d}()`, `(int)a.get${d}()`);
  }
  check("setSize(double,double)", measure("a"), "a.setSize(123,456);");
  check(
    "setImageableArea(double,double,double,double)",
    measure("a"),
    "a.setImageableArea(-3,4,280,320);"
  );
  check("clone()", "a.clone()!=a");
}
{
  const check = family(format, page);
  check("PageFormat()", measure("f"), "", `var f=new ${format}();`);
  for (const d of dims) {
    check(
      `get${d}()`,
      `x+"/"+y+"/"+(int)f.get${d}()`,
      `int x=(int)f.get${d}();f.setOrientation(0);int y=(int)f.get${d}();f.setOrientation(2);`
    );
  }
  check(
    "getMatrix()",
    [0, 1, 2, 3, 4, 5].map((i) => `(int)m[${i}]+"/"+(int)n[${i}]`).join('+"/"+'),
    "f.setOrientation(0);var m=f.getMatrix();f.setOrientation(2);var n=f.getMatrix();"
  );
  check("getPaper()", "(int)f.getPaper().getWidth()", "f.getPaper().setSize(45,67);");
  check(`setPaper(${paper})`, measure("f"), "a.setSize(22,33);");
  check("getOrientation()", "f.getOrientation()");
  check("setOrientation(int)", measure("f"), "f.setOrientation(2);");
  check("clone()", "f.clone()!=f");
  for (const name of ["PORTRAIT", "LANDSCAPE", "REVERSE_LANDSCAPE"]) {
    check(name, measure("f"), `f.setOrientation(${format}.${name});`);
  }
}
{
  const init =
    page +
    `${printable} draw=(g,q,index)->index<2?0:1;var b=new ${book}();b.append(draw,f,3);`;
  const check = family(book, init);
  check("Book()", "b.getNumberOfPages()", "", `var b=new ${book}();`);
  check(`append(${printable},${format})`, "b.getNumberOfPages()", "b.append(draw,f);");
  check(`append(${printable},${format},int)`, "b.getPageFormat(2)==f");
  check(
    `setPage(int,${printable},${format})`,
    "b.getPageFormat(1)==other&&b.getPageFormat(2)==f",
    `var other=new ${format}();b.setPage(1,draw,other);`
  );
  for (const owner of [book, pageable]) {
    const query = family(owner, init + `${owner} v=b;`);
    query("getNumberOfPages()", "v.getNumberOfPages()");
    query(
      "getPageFormat(int)",
      "v.getPageFormat(1).getOrientation()",
      "f.setOrientation(2);"
    );
    query("getPrintable(int)", "v.getPrintable(0)==draw");
  }
  family(pageable, "")(
    "UNKNOWN_NUMBER_OF_PAGES",
    pageable + ".UNKNOWN_NUMBER_OF_PAGES"
  );
  const print = family(printable, init);
  print(
    `print(${pkg}Graphics,${format},int)`,
    "answer",
    'int answer=0;try{answer=draw.print(null,f,3);}catch(Exception e){throw new RuntimeException("print failed");}'
  );
  for (const name of ["NO_SUCH_PAGE", "PAGE_EXISTS"]) {
    print(name, printable + "." + name);
  }
}
const container = pkg + "Container",
  component = pkg + "Component",
  orientation = pkg + "ComponentOrientation",
  constraints = pkg + "GridBagConstraints",
  panel = pkg + "Panel";
const box = (v: string) =>
  ["X", "Y", "Width", "Height"].map((k) => `${v}.get${k}()`).join('+"/"+');
const size = (v: string) => `${v}.width+"/"+${v}.height`;
const dimsSetup = ["x", "y", "z"]
  .map(
    (name, i) =>
      `var ${name}=new java.awt.Canvas();${name}.setPreferredSize(new java.awt.Dimension(${18 + i * 7},${10 + i * 6}));${name}.setMinimumSize(new java.awt.Dimension(${9 + i},${6 + i * 2}));`
  )
  .join("");
const children = 'p.add(x,"North");p.add(y,"West");p.add(z,"Center");';
const parent = (manager: string) =>
  `var p=new ${panel}(${manager});p.setSize(87,65);` + dimsSetup;
const boxes = ["x", "y", "z"].map(box).join('+"/"+');
const visibility = 'x.isVisible()+"/"+y.isVisible()+"/"+z.isVisible()';
const layoutArgs: Record<string, string> = {
  GridLayout: "2,0,3,4",
  FlowLayout: "2,4,6",
  BorderLayout: "3,4",
  CardLayout: "3,4"
};
for (const [name, args] of Object.entries(layoutArgs)) {
  const owner = pkg + name;
  const construct = `var a=new ${owner}(${args});`;
  const empty = construct + parent("a");
  const init = empty + children;
  const check = family(owner, init);
  check(`${name}()`, "a.toString()", "", `var a=new ${owner}();`);
  check(`${name}(${args.split(",").map(() => "int")})`, "a.toString()");
  check("toString()", "a.toString()");
  for (const gap of ["Hgap", "Vgap"]) {
    check(`get${gap}()`, `a.get${gap}()`);
    check(`set${gap}(int)`, `a.get${gap}()`, `a.set${gap}(11);`);
  }
  for (const op of ["minimumLayoutSize", "preferredLayoutSize"]) {
    check(`${op}(${container})`, size("d"), `var d=a.${op}(p);`);
  }
  check(
    `layoutContainer(${container})`,
    boxes,
    `p.setComponentOrientation(${orientation}.RIGHT_TO_LEFT);a.layoutContainer(p);`
  );
  if (name === "GridLayout") {
    check("GridLayout(int,int)", "a.toString()", "", `var a=new ${owner}(0,3);`);
    for (const property of ["Rows", "Columns"]) {
      check(`get${property}()`, `a.get${property}()`);
      check(`set${property}(int)`, boxes, `a.set${property}(3);a.layoutContainer(p);`);
    }
  }
  if (name === "FlowLayout") {
    check("FlowLayout(int)", "a.getAlignment()", "", `var a=new ${owner}(3);`);
    check("getAlignment()", "a.getAlignment()");
    check("setAlignment(int)", boxes, "a.setAlignment(3);a.layoutContainer(p);");
    check("getAlignOnBaseline()", "a.getAlignOnBaseline()");
    check(
      "setAlignOnBaseline(boolean)",
      "a.getAlignOnBaseline()",
      "a.setAlignOnBaseline(true);"
    );
    for (const field of ["LEFT", "RIGHT", "CENTER", "LEADING", "TRAILING"]) {
      check(
        field,
        boxes,
        `a.setAlignment(${owner}.${field});p.setSize(63,72);p.doLayout();`
      );
    }
  }
  if (name === "CardLayout" || name === "BorderLayout") {
    for (const axis of ["X", "Y"]) {
      check(
        `getLayoutAlignment${axis}(${container})`,
        `(int)(a.getLayoutAlignment${axis}(p)*10)`
      );
    }
    check(
      `maximumLayoutSize(${container})`,
      size("d"),
      "var d=a.maximumLayoutSize(p);"
    );
    check(
      `invalidateLayout(${container})`,
      boxes,
      "a.invalidateLayout(p);p.doLayout();"
    );
    const border = name === "BorderLayout";
    check(
      `addLayoutComponent(${component},java.lang.Object)`,
      border ? "a.getConstraints(x)" : "y.isVisible()",
      'a.addLayoutComponent(x,"North");a.addLayoutComponent(y,"South");',
      empty
    );
    check(
      `addLayoutComponent(java.lang.String,${component})`,
      border ? 'a.getLayoutComponent("East")==x' : "y.isVisible()",
      'a.addLayoutComponent("East",x);a.addLayoutComponent("West",y);',
      empty
    );
    check(
      `removeLayoutComponent(${component})`,
      border ? "a.getConstraints(x)==null" : visibility,
      "a.removeLayoutComponent(x);"
    );
  }
  if (name === "CardLayout") {
    for (const op of ["first", "last", "next", "previous"]) {
      check(`${op}(${container})`, visibility, `a.show(p,"West");a.${op}(p);`);
    }
    check(`show(${container},java.lang.String)`, visibility, 'a.show(p,"Center");');
  }
  if (name === "BorderLayout") {
    check(`getConstraints(${component})`, "a.getConstraints(y)");
    check("getLayoutComponent(java.lang.Object)", 'a.getLayoutComponent("North")==x');
    check(
      `getLayoutComponent(${container},java.lang.Object)`,
      'a.getLayoutComponent(p,"West")==z',
      'a.addLayoutComponent(z,"Before");'
    );
    for (const key of [
      "AFTER_LAST_LINE",
      "AFTER_LINE_ENDS",
      "BEFORE_FIRST_LINE",
      "BEFORE_LINE_BEGINS",
      "CENTER",
      "EAST",
      "LINE_END",
      "LINE_START",
      "NORTH",
      "PAGE_END",
      "PAGE_START",
      "SOUTH",
      "WEST"
    ]) {
      check(key, box("x"), `p.add(x,${owner}.${key});p.doLayout();`, empty);
    }
  }
}
{
  const init = `var a=new ${constraints}(2,3,4,5,0.25,0.75,16,3,new java.awt.Insets(4,5,6,7),8,9);`;
  const check = family(constraints, init);
  check(
    "GridBagConstraints()",
    'a.gridx+"/"+a.gridy+"/"+a.gridwidth+"/"+a.anchor',
    "",
    `var a=new ${constraints}();`
  );
  check(
    `GridBagConstraints(int,int,int,int,double,double,int,int,${pkg}Insets,int,int)`,
    'a.anchor+"/"+a.fill+"/"+a.insets.left'
  );
  check("clone()", "a.clone()!=a");
  for (const key of [
    "gridx",
    "gridy",
    "gridwidth",
    "gridheight",
    "ipadx",
    "ipady",
    "anchor",
    "fill",
    "weightx",
    "weighty",
    "insets"
  ]) {
    check(
      key,
      key === "insets"
        ? "a.insets.left"
        : key.startsWith("weight")
          ? `(int)(a.${key}*16)`
          : `a.${key}`
    );
  }
  for (const key of [
    "ABOVE_BASELINE",
    "ABOVE_BASELINE_LEADING",
    "ABOVE_BASELINE_TRAILING",
    "BASELINE",
    "BASELINE_LEADING",
    "BASELINE_TRAILING",
    "BELOW_BASELINE",
    "BELOW_BASELINE_LEADING",
    "BELOW_BASELINE_TRAILING",
    "CENTER",
    "EAST",
    "FIRST_LINE_END",
    "FIRST_LINE_START",
    "LAST_LINE_END",
    "LAST_LINE_START",
    "LINE_END",
    "LINE_START",
    "NORTH",
    "NORTHEAST",
    "NORTHWEST",
    "PAGE_END",
    "PAGE_START",
    "SOUTH",
    "SOUTHEAST",
    "SOUTHWEST",
    "WEST",
    "BOTH",
    "HORIZONTAL",
    "NONE",
    "VERTICAL",
    "RELATIVE",
    "REMAINDER"
  ]) {
    const field = ["BOTH", "HORIZONTAL", "NONE", "VERTICAL"].includes(key)
      ? "fill"
      : key === "RELATIVE"
        ? "gridx"
        : key === "REMAINDER"
          ? "gridwidth"
          : "anchor";
    check(key, `a.${field}`, `a.${field}=${constraints}.${key};`);
  }
}
{
  const root = parent("new java.awt.GridLayout(1,0,3,4)") + children;
  const check = family(container, root);
  check("getLayout()", "p.getLayout().toString()");
  check(
    `setLayout(${pkg}LayoutManager)`,
    boxes,
    "p.setLayout(new java.awt.FlowLayout());p.doLayout();"
  );
  for (const op of ["layout", "doLayout"]) {
    check(`${op}()`, boxes, `p.${op}();`);
  }
  check(
    `applyComponentOrientation(${orientation})`,
    "x.getComponentOrientation().isLeftToRight()",
    `p.applyComponentOrientation(${orientation}.RIGHT_TO_LEFT);`
  );
  const dir = family(orientation, root);
  for (const key of ["LEFT_TO_RIGHT", "RIGHT_TO_LEFT", "UNKNOWN"]) {
    dir(key, boxes, `p.applyComponentOrientation(${orientation}.${key});p.doLayout();`);
  }
  dir("isHorizontal()", "p.getComponentOrientation().isHorizontal()");
  dir("isLeftToRight()", "p.getComponentOrientation().isLeftToRight()");
  const pc = family(panel, root);
  pc("Panel()", "p.getLayout().toString()", "", `var p=new ${panel}();`);
  pc(`Panel(${pkg}LayoutManager)`, "p.getLayout().toString()");
  family(pkg + "Canvas", root)("Canvas()", "x.isVisible()");
  for (const kind of ["LayoutManager", "LayoutManager2"]) {
    const base = `${pkg}${kind} a=new java.awt.BorderLayout(3,4);` + parent("a");
    const q = family(pkg + kind, base + children);
    if (kind === "LayoutManager") {
      for (const op of ["minimumLayoutSize", "preferredLayoutSize"]) {
        q(`${op}(${container})`, size("d"), `var d=a.${op}(p);`);
      }
      q(`layoutContainer(${container})`, boxes, "a.layoutContainer(p);");
      q(
        `removeLayoutComponent(${component})`,
        box("z"),
        "a.removeLayoutComponent(x);p.doLayout();"
      );
      q(
        `addLayoutComponent(java.lang.String,${component})`,
        box("x"),
        'a.addLayoutComponent("East",x);p.doLayout();',
        base
      );
    } else {
      for (const axis of ["X", "Y"]) {
        q(
          `getLayoutAlignment${axis}(${container})`,
          `(int)(a.getLayoutAlignment${axis}(p)*10)`
        );
      }
      q(`maximumLayoutSize(${container})`, size("d"), "var d=a.maximumLayoutSize(p);");
      q(`invalidateLayout(${container})`, boxes, "a.invalidateLayout(p);p.doLayout();");
      q(
        `addLayoutComponent(${component},java.lang.Object)`,
        box("x"),
        'a.addLayoutComponent(x,"West");p.doLayout();',
        base
      );
    }
  }
}
