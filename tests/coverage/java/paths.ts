import type { Case } from "./cases.ts";

export const paths: Case[] = [];
const pkg = "java.awt.geom.",
  point = pkg + "Point2D",
  rect = pkg + "Rectangle2D",
  line = pkg + "Line2D",
  it = pkg + "PathIterator",
  tx = pkg + "AffineTransform";
const translate = `${tx}.getTranslateInstance(3,-2)`,
  pt = (x: number, y: number) => `new ${point}.Double(${x},${y})`,
  box = `new ${rect}.Double(3,1,2,2)`,
  seg = `new ${line}.Double(3,-2,3,8)`;
const pair = "double,double",
  four = pair + "," + pair;

function family(type: string, init: string) {
  return (signature: string, expression: string, action = "", setup = init) => {
    const api = pkg + type + "." + signature;
    paths.push({
      id: "paths-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + action,
      expression
    });
  };
}

const bounds = (v: string) =>
  ["X", "Y", "Width", "Height"].map((f) => `(int)(${v}.get${f}()*8)`).join('+"/"+');
const xy = (v: string) => `(int)(${v}.getX()*8)+"/"+(int)(${v}.getY()*8)`;
const current = xy("a.getCurrentPoint()");
const polygon =
  "a.moveTo(0,0);a.lineTo(10,0);a.lineTo(10,8);a.lineTo(0,8);a.closePath();";
const draw = `var a=new ${pkg}Path2D.Double(0);` + polygon;
const walk =
  "var buf=new double[6];int code=0;while(!i.isDone()){int k=i.currentSegment(buf);code=code*7+k+1;if(k!=4)code+=(int)(buf[0]*4);i.next();}";

function hit(check: ReturnType<typeof family>, objects: boolean) {
  check(`contains(${pair})`, 'a.contains(4,2)+"/"+a.contains(18,12)');
  check(`contains(${four})`, 'a.contains(3,1,2,2)+"/"+a.contains(4,2,18,21)');
  check(`intersects(${four})`, 'a.intersects(3,1,2,2)+"/"+a.intersects(-8,-4,2,2)');
  if (objects) {
    check(`contains(${point})`, `a.contains(${pt(4, 2)})`);
    check(`contains(${rect})`, `a.contains(${box})`);
    check(`intersects(${rect})`, `a.intersects(${box})`);
  }
}

function iterator(check: ReturnType<typeof family>, flat = false) {
  check(
    `getPathIterator(${tx}${flat ? ",double" : ""})`,
    "code",
    `var i=a.getPathIterator(${translate}${flat ? ",1.5" : ""});` + walk
  );
}

for (const type of ["Path2D", "Path2D.Double", "Path2D.Float", "GeneralPath"]) {
  const name = type.split(".").at(-1);
  const owner = pkg + type;
  const check = family(
    type,
    `var a=new ${type === "Path2D" ? owner + ".Double" : owner}(0);` + polygon
  );
  if (type !== "Path2D") {
    for (const [params, args] of [
      ["", ""],
      ["int", "0"],
      ["int,int", "0,3"],
      ["java.awt.Shape", box],
      ...(type === "GeneralPath"
        ? []
        : [[`java.awt.Shape,${tx}`, `${box},${translate}`]])
    ]) {
      check(
        `${name}(${params})`,
        args.startsWith("new") ? bounds("a.getBounds2D()") : "a.getWindingRule()",
        "",
        `var a=new ${owner}(${args});`
      );
    }
    if (type === "GeneralPath") {
      continue;
    }
    iterator(check);
    check("getBounds2D()", bounds("a.getBounds2D()"), "a.quadTo(-3,13,4,2);");
  } else {
    hit(check, true);
    iterator(check, true);
    check("getCurrentPoint()", current, "a.moveTo(6,1);a.lineTo(9,2);");
    check("getBounds()", bounds("a.getBounds()"));
    check("getWindingRule()", "a.getWindingRule()");
    check("setWindingRule(int)", "a.getWindingRule()", "a.setWindingRule(1);");
    check("reset()", "a.getCurrentPoint()==null", "a.reset();");
    check("closePath()", current, "a.moveTo(5,4);a.lineTo(7,8);a.closePath();");
    check("append(java.awt.Shape,boolean)", current, `a.append(${seg},true);`);
    check(
      `createTransformedShape(${tx})`,
      bounds("s.getBounds2D()"),
      `var s=a.createTransformedShape(${translate});`
    );
  }
  check(
    `append(${it},boolean)`,
    current,
    `a.append(${seg}.getPathIterator(null),false);`
  );
  check("clone()", "a.clone()!=a");
  check("trimToSize()", current, "a.trimToSize();a.lineTo(4,7);");
  check(`transform(${tx})`, bounds("a.getBounds2D()"), `a.transform(${translate});`);
  for (const kind of type === "Path2D.Float" ? ["float", "double"] : ["double"]) {
    for (const [op, count] of [
      ["moveTo", 2],
      ["lineTo", 2],
      ["quadTo", 4],
      ["curveTo", 6]
    ] as const) {
      const args = Array.from(
        { length: count },
        (_, i) => `${i + 3}.25${kind === "float" ? "f" : "d"}`
      );
      check(`${op}(${args.map(() => kind)})`, current, `a.${op}(${args});`);
    }
  }
}
for (const type of ["FlatteningPathIterator", "PathIterator"]) {
  const flat = type === "FlatteningPathIterator";
  const source = "a.getPathIterator(null)";
  const start = draw + "a.quadTo(5,8,10,0);";
  const make = (args: string) =>
    `var i=new ${pkg}FlatteningPathIterator(${source},${args});`;
  const check = family(type, start + (flat ? make("1.5,3") : `var i=${source};`));
  if (flat) {
    check(`${type}(${it},double)`, "i.getRecursionLimit()", make("0.5"), start);
    check(`${type}(${it},double,int)`, "i.getRecursionLimit()");
    check("getFlatness()", "(int)(i.getFlatness()*4)");
    check("getRecursionLimit()", "i.getRecursionLimit()");
  }
  check("isDone()", "i.isDone()", "while(!i.isDone())i.next();");
  check("getWindingRule()", "i.getWindingRule()");
  check("next()", "code", walk);
  for (const kind of ["float", "double"]) {
    check(
      `currentSegment(${kind}[])`,
      'i.currentSegment(b)+"/"+(int)b[0]',
      `var b=new ${kind}[6];i.next();`
    );
  }
}
for (const type of ["Line2D", "QuadCurve2D", "CubicCurve2D"]) {
  const n = type === "Line2D" ? 2 : type === "QuadCurve2D" ? 3 : 4;
  const owner = pkg + type;
  const args = n === 2 ? "0,0,10,4" : n === 3 ? "0,0,5,10,10,0" : "0,0,2,10,8,10,10,0";
  const make = `new ${owner}.Double(${args})`;
  const check = family(type, `var a=${make};`);
  hit(check, true);
  iterator(check);
  iterator(check, true);
  check("clone()", "a.clone()!=a");
  check("getBounds()", bounds("a.getBounds()"));
  if (n !== 2) {
    check("getBounds2D()", bounds("a.getBounds2D()"));
  }
  for (const op of [
    "getX1",
    "getX2",
    "getY1",
    "getY2",
    ...(n === 3
      ? ["getCtrlX", "getCtrlY"]
      : n === 4
        ? ["getCtrlX1", "getCtrlX2", "getCtrlY1", "getCtrlY2"]
        : [])
  ]) {
    check(`${op}()`, `(int)a.${op}()`);
  }
  for (const op of [
    "getP1",
    "getP2",
    ...(n === 3 ? ["getCtrlPt"] : n === 4 ? ["getCtrlP1", "getCtrlP2"] : [])
  ]) {
    check(`${op}()`, xy(`a.${op}()`));
  }
  const op = n === 2 ? "setLine" : "setCurve";
  const pts = Array.from({ length: n }, (_, i) => pt(i + 1, 7 - i));
  check(`${op}(${owner})`, xy("a.getP2()"), `a.${op}(new ${owner}.Double());`);
  check(`${op}(${pts.map(() => point)})`, xy("a.getP2()"), `a.${op}(${pts});`);
  check(
    `${op}(${pts.map(() => pair)})`,
    xy("a.getP1()"),
    `a.${op}(${pts.map((_, i) => `${i + 2},${i + 4}`)});`
  );
  if (n === 2) {
    for (const op of [
      "ptLineDist",
      "ptLineDistSq",
      "ptSegDist",
      "ptSegDistSq",
      "relativeCCW"
    ]) {
      check(`${op}(${pair})`, `(int)(a.${op}(15,1)*16)`);
      check(`${op}(${point})`, `(int)(a.${op}(${pt(12, 2)})*16)`);
    }
  } else {
    for (const op of ["getFlatness", "getFlatnessSq"]) {
      check(`${op}()`, `(int)(a.${op}()*8)`);
    }
    check(
      "setCurve(double[],int)",
      xy("a.getP1()"),
      `a.setCurve(new double[]{8,3,${args}},1);`
    );
    check(
      `subdivide(${owner},${owner})`,
      xy("a.getP2()") + '+"/"+' + xy("b.getP1()"),
      `var b=new ${owner}.Double();a.subdivide(a,b);`
    );
  }
}
{
  const check = family("Point2D", `var a=${pt(-1, 2)};`);
  for (const op of ["distance", "distanceSq"]) {
    check(`${op}(${point})`, `(int)a.${op}(${pt(2, 6)})`);
    check(`${op}(${pair})`, `(int)a.${op}(5,10)`);
  }
  check("getX()", "(int)a.getX()");
  check("getY()", "(int)a.getY()");
  check("clone()", "a.equals(a.clone())&&a!=a.clone()");
  check("equals(java.lang.Object)", `a.equals(new ${point}.Float(-1,2))`);
  check(`setLocation(${point})`, xy("a"), `a.setLocation(${pt(4, 8)});`);
  check(`setLocation(${pair})`, xy("a"), "a.setLocation(3,9);");
}
for (const type of [
  "RectangularShape",
  "Rectangle2D",
  "Ellipse2D",
  "RoundRectangle2D"
]) {
  const owner = pkg + (type === "RectangularShape" ? "Rectangle2D" : type);
  const make = `new ${owner}.Double(0,0,10,8${type === "RoundRectangle2D" ? ",4,6" : ""})`;
  const check = family(type, `var a=${make};`);
  if (type === "RectangularShape") {
    for (const op of [
      "getX",
      "getY",
      "getWidth",
      "getHeight",
      "getCenterX",
      "getCenterY",
      "getMinX",
      "getMinY",
      "getMaxX",
      "getMaxY"
    ]) {
      check(`${op}()`, `(int)(a.${op}()*4)`, "a.setFrame(-3,7,11,9);");
    }
    check("getBounds()", bounds("a.getBounds()"), "a.setFrame(-1.5,3.25,5.25,8.5);");
    check("getFrame()", bounds("a.getFrame()"));
    check("clone()", "a.equals(a.clone())&&a!=a.clone()");
    check("isEmpty()", "a.isEmpty()", "a.setFrame(1,2,0,8);");
    check(`setFrame(${rect})`, bounds("a"), `a.setFrame(${box});`);
    check(
      `setFrame(${point},${pkg}Dimension2D)`,
      bounds("a"),
      `a.setFrame(${pt(2, 3)},new java.awt.Dimension(4,7));`
    );
    for (const op of ["setFrameFromCenter", "setFrameFromDiagonal"]) {
      check(`${op}(${four})`, bounds("a"), `a.${op}(5,4,-1,9);`);
      check(
        `${op}(${point},${point})`,
        bounds("a"),
        `a.${op}(${pt(5, 4)},${pt(-1, 9)});`
      );
    }
    check(`contains(${point})`, `a.contains(${pt(2, 4)})`);
    check(`contains(${rect})`, `a.contains(${box})`);
    check(`intersects(${rect})`, `a.intersects(${box})`);
    iterator(check, true);
  } else {
    hit(check, false);
    iterator(check);
    check("equals(java.lang.Object)", `a.equals(${make})`);
  }
  if (type === "Rectangle2D") {
    iterator(check, true);
    check("getBounds2D()", bounds("a.getBounds2D()"));
    check(`setRect(${rect})`, bounds("a"), `a.setRect(${box});`);
    check(`setRect(${four})`, bounds("a"), "a.setRect(-3,7,8,9);");
    for (const op of ["createIntersection", "createUnion"]) {
      check(`${op}(${rect})`, bounds(`a.${op}(new ${rect}.Double(5,-3,10,10))`));
    }
    check(`outcode(${point})`, `a.outcode(${pt(-5, 9)})`);
    check(`outcode(${pair})`, "a.outcode(15,-2)");
    check(`add(${pair})`, bounds("a"), "a.add(-3,11);");
    check(`add(${point})`, bounds("a"), `a.add(${pt(13, -2)});`);
    check(`add(${rect})`, bounds("a"), `a.add(new ${rect}.Double(5,-2,8,9));`);
  }
  if (type !== "Ellipse2D") {
    check(`setFrame(${four})`, bounds("a"), "a.setFrame(2,4,6,7);");
  }
  if (type === "RoundRectangle2D") {
    check("getArcWidth()", "(int)a.getArcWidth()");
    check("getArcHeight()", "(int)a.getArcHeight()");
    check(
      `setRoundRect(${four},${pair})`,
      "(int)a.getArcWidth()",
      "a.setRoundRect(1,3,5,7,9,11);"
    );
    check(
      `setRoundRect(${owner})`,
      "(int)a.getArcWidth()",
      `a.setRoundRect(new ${owner}.Double(1,2,3,4,5,6));`
    );
  }
}
for (const type of ["Rectangle2D", "Line2D"]) {
  const check = family(type, `var a=new ${pkg}${type}.Double(0,0,10,8);`);
  check(`intersectsLine(${line})`, `a.intersectsLine(${seg})`);
  check(
    `intersectsLine(${four})`,
    'a.intersectsLine(-1,3,9,1)+"/"+a.intersectsLine(-5,1,-2,7)'
  );
}
