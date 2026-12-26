import type { Case } from "./cases.ts";

export const awt: Case[] = [];
const point = "new java.awt.Point(-4,7)",
  dim = "new java.awt.Dimension(12,9)",
  rect = "new java.awt.Rectangle(-2,3,11,8)",
  other = "new java.awt.Rectangle(4,1,7,6)";

function family(type: string, init: string, observe: string) {
  const owner = "java.awt." + type;
  function check(member: string, expression = observe, action = "", value = init) {
    const api = owner + "." + member;
    awt.push({
      id: "awt-" + api,
      api,
      section: "",
      batch: true,
      setup: `var a=${value};${action}`,
      expression
    });
  }
  function ctor(params: string, args: string) {
    check(`${type.split(".").at(-1)}(${params})`, observe, "", `new ${owner}(${args})`);
  }
  function mutate(name: string, params: string, args: string) {
    check(`${name}(${params})`, observe, `a.${name}(${args});`);
  }
  return { check, ctor, mutate };
}

for (const [type, init] of Object.entries({
  Point: point,
  Dimension: dim,
  Rectangle: rect,
  Insets: "new java.awt.Insets(1,2,3,4)"
})) {
  const { check, ctor, mutate } = family(type, init, "a.toString()");
  check("toString()");
  check("equals(java.lang.Object)", `a.equals(${init})`);
  if (type === "Insets") {
    ctor("int,int,int,int", "1,2,3,4");
    mutate("set", "int,int,int,int", "9,8,7,6");
    check("clone()", "b.toString()", "var b=a.clone();a.left=98;");
    for (const f of ["top", "left", "bottom", "right"]) {
      check(f, "a." + f);
    }
    continue;
  }
  ctor("", "");
  ctor("int,int", "6,9");
  ctor("java.awt." + type, init);
  if (type !== "Dimension") {
    for (const f of ["x", "y"]) {
      check(f, "a." + f);
      check(`get${f.toUpperCase()}()`, `(int)a.get${f.toUpperCase()}()`);
    }
    check("getLocation()", "a.getLocation().toString()");
    mutate("setLocation", "java.awt.Point", "new java.awt.Point(8,4)");
    for (const name of ["move", "setLocation", "translate"]) {
      mutate(name, "int,int", "9,-6");
    }
    if (type === "Point") {
      mutate("setLocation", "double,double", "-3.5,7.8");
    }
  }
  if (type !== "Point") {
    for (const f of ["width", "height"]) {
      check(f, "a." + f);
      const name = "get" + f[0].toUpperCase() + f.slice(1) + "()";
      check(name, "(int)a." + name);
    }
    check("getSize()", "a.getSize().toString()");
    mutate("setSize", "java.awt.Dimension", "new java.awt.Dimension(21,34)");
    mutate("setSize", "int,int", "8,19");
    if (type === "Dimension") {
      mutate("setSize", "double,double", "-2.7,7.3");
    }
  }
  if (type !== "Rectangle") {
    continue;
  }
  ctor("java.awt.Point", point);
  ctor("java.awt.Dimension", dim);
  ctor("java.awt.Point,java.awt.Dimension", point + "," + dim);
  ctor("int,int,int,int", "3,5,7,11");
  for (const name of ["getBounds", "getBounds2D"]) {
    check(name + "()", `a.${name}().toString()`);
  }
  for (const name of ["reshape", "setBounds"]) {
    mutate(name, "int,int,int,int", "2,4,9,15");
  }
  for (const name of ["resize", "grow", "add"]) {
    mutate(name, "int,int", "12,19");
  }
  mutate("setRect", "double,double,double,double", "-3.4,2.2,7.6,9.2");
  mutate("add", "java.awt.Point", point);
  for (const name of ["setBounds", "add"]) {
    mutate(name, "java.awt.Rectangle", other);
  }
  for (const name of ["union", "intersection"]) {
    check(name + "(java.awt.Rectangle)", `a.${name}(${other}).toString()`);
  }
  for (const name of ["contains", "intersects"]) {
    check(name + "(java.awt.Rectangle)", `a.${name}(${other})`);
  }
  for (const name of ["contains", "inside"]) {
    check(name + "(int,int)", `a.${name}(-2,4)+"/"+a.${name}(9,4)`);
  }
  check("contains(java.awt.Point)", `a.contains(${point})`);
  check("contains(int,int,int,int)", "a.contains(1,4,5,5)");
  check("outcode(double,double)", "a.outcode(-3,14)");
  check("isEmpty()", "a.isEmpty()");
}
const color = "new java.awt.Color(2,131,235,98)",
  font = 'new java.awt.Font("Dialog",3,17)';
{
  const { check, ctor } = family("Color", color, "a.getRGB()");
  ctor("int", "1193046");
  ctor("float,float,float", "0f,0.5f,1f");
  ctor("float,float,float,float", "0.25f,0.3f,0.6f,0.9f");
  ctor("int,boolean", "305419896,true");
  ctor("int,int,int", "23,99,117");
  ctor("int,int,int,int", "8,123,226,177");
  for (const name of ["brighter", "darker"]) {
    check(name + "()", `a.${name}().getRGB()`);
  }
  for (const name of [
    "getComponents",
    "getRGBComponents",
    "getColorComponents",
    "getRGBColorComponents"
  ]) {
    check(
      name + "(float[])",
      `(int)(v[1]*10000)+"/"+v.length`,
      `var v=a.${name}(null);`
    );
  }
}
{
  const { check, ctor } = family(
    "Font",
    font,
    'a.getName()+"/"+a.getStyle()+"/"+a.getSize()'
  );
  ctor("java.lang.String,int,int", '"Serif",2,21');
  for (const name of [
    "getName",
    "getStyle",
    "getSize",
    "isBold",
    "isItalic",
    "isPlain"
  ]) {
    check(name + "()", `a.${name}()`);
  }
  check("getSize2D()", "(int)(a.getSize2D()*2)");
  check("deriveFont(int)", "a.deriveFont(1).getStyle()");
  check("deriveFont(int,float)", "(int)(a.deriveFont(0,14.5f).getSize2D()*2)");
  check("equals(java.lang.Object)", `a.equals(${font})`);
}
const stroke = "new java.awt.BasicStroke(2.5f,1,2,8f,new float[]{3f,5f},1.5f)";
{
  const { check, ctor } = family(
    "BasicStroke",
    stroke,
    '(int)(a.getLineWidth()*2)+"/"+a.getEndCap()+"/"+a.getLineJoin()+"/"+(int)a.getMiterLimit()+"/"+(int)a.getDashPhase()'
  );
  ctor("", "");
  ctor("float", "2.5f");
  check("equals(java.lang.Object)", `a.equals(${stroke})`);
  ctor("float,int,int", "3f,0,1");
  ctor("float,int,int,float", "4f,1,0,7f");
  ctor("float,int,int,float,float[],float", "2.5f,1,2,8f,new float[]{3f,5f},1.5f");
  for (const name of [
    "getLineWidth",
    "getEndCap",
    "getLineJoin",
    "getMiterLimit",
    "getDashPhase"
  ]) {
    check(name + "()", `(int)(a.${name}()*2)`);
  }
  check(
    "getDashArray()",
    "(int)a.getDashArray()[1]",
    "var d=a.getDashArray();d[1]=99f;"
  );
}
const tx = "java.awt.geom.AffineTransform",
  matrix = `new ${tx}(2,1,0,4,6,8)`,
  delta = `new ${tx}(3,0,1,2,5,7)`;
{
  const { check } = family("Font", font, "");
  check(
    `deriveFont(${tx})`,
    '(int)b.getTransform().getScaleY()+"/"+b.getStyle()',
    `var t=${matrix};var b=a.deriveFont(t);t.setToIdentity();`
  );
  check(
    `deriveFont(int,${tx})`,
    '(int)b.getTransform().getTranslateX()+"/"+b.getStyle()',
    `var b=a.deriveFont(1,${matrix});`
  );
  check(
    "getTransform()",
    "(int)b.getTransform().getScaleX()",
    `var b=a.deriveFont(${matrix});b.getTransform().setToIdentity();`
  );
  check("isTransformed()", `a.deriveFont(${matrix}).isTransformed()`);
}
const observe = (v: string) =>
  ["ScaleX", "ShearY", "ShearX", "ScaleY", "TranslateX", "TranslateY"]
    .map((f) => `(int)(${v}.get${f}()*16)`)
    .join('+"/"+');
{
  const { check, ctor, mutate } = family("geom.AffineTransform", matrix, observe("a"));
  ctor("", "");
  ctor(tx, matrix);
  for (const kind of ["float", "double"]) {
    ctor(
      Array(6).fill(kind).join(","),
      kind === "float" ? "2f,1f,0f,4f,6f,8f" : "2d,1d,0d,4d,6d,8d"
    );
    ctor(kind + "[]", `new ${kind}[]{1,2,3,4,5,6}`);
  }
  for (const f of [
    "ScaleX",
    "ShearY",
    "ShearX",
    "ScaleY",
    "TranslateX",
    "TranslateY",
    "Determinant"
  ]) {
    check("get" + f + "()", `(int)a.get${f}()`);
  }
  check("isIdentity()", "a.isIdentity()");
  check("equals(java.lang.Object)", `a.equals(${matrix})`);
  check("clone()", "b.equals(a)", "var b=a.clone();a.translate(8,2);");
  check(
    "getMatrix(double[])",
    '(int)v[1]+"/"+(int)v[5]',
    "var v=new double[6];a.getMatrix(v);"
  );
  for (const name of [
    "translate",
    "scale",
    "shear",
    "setToScale",
    "setToTranslation",
    "setToShear"
  ]) {
    mutate(name, "double,double", "3,5");
  }
  for (const name of ["quadrantRotate", "setToQuadrantRotation"]) {
    mutate(name, "int", "-1");
    mutate(name, "int,double,double", "1,3,7");
  }
  for (const name of ["setTransform", "concatenate", "preConcatenate"]) {
    mutate(name, tx, delta);
  }
  mutate("setTransform", Array(6).fill("double").join(","), "3,4,5,6,7,8");
  mutate("setToIdentity", "", "");
  const guarded = (body: string) =>
    `try{${body}}catch(Exception ex){throw new RuntimeException("unexpected singular matrix");}`;
  check("invert()", observe("a"), guarded("a.invert();"));
  check("createInverse()", observe("a"), guarded("a=a.createInverse();"));
  check(
    "transform(float[],int,double[],int,int)",
    '(int)v[1]+"/"+(int)v[2]',
    "var v=new double[4];a.transform(new float[]{2,3,4,5},0,v,0,2);"
  );
  for (const name of ["transform", "deltaTransform", "inverseTransform"]) {
    check(
      name + "(java.awt.geom.Point2D,java.awt.geom.Point2D)",
      '(int)(p.getX()*16)+"/"+(int)(p.getY()*16)',
      `var p=new java.awt.geom.Point2D.Double(3,7);${guarded(`a.${name}(p,p);`)}`
    );
    check(
      name + "(double[],int,double[],int,int)",
      '(int)(v[2]*16)+"/"+(int)(v[5]*16)',
      `var v=new double[]{1,2,3,4,5,6};${guarded(`a.${name}(v,0,v,2,2);`)}`
    );
  }
}
const image = "new java.awt.image.BufferedImage(8,6,2)",
  graphics = image + ".createGraphics()";
{
  const { check } = family("image.BufferedImage", image, "");
  for (const name of ["createGraphics", "getGraphics"]) {
    check(name + "()", `a.${name}().getColor().getRGB()`);
  }
}
for (const type of ["Graphics", "Graphics2D"]) {
  const { check } = family(type, graphics, "");
  for (const [prop, param, value, read] of type === "Graphics"
    ? [
        ["Color", "Color", color, "getRGB()"],
        ["Font", "Font", font, "getSize()"]
      ]
    : [
        ["Background", "Color", color, "getRGB()"],
        ["Paint", "Paint", color, `equals(${color})`],
        ["Stroke", "Stroke", "new java.awt.BasicStroke(3f)", "equals(s)"]
      ]) {
    const setup = `var s=${value};a.set${prop}(s);`;
    const expr = `a.get${prop}().${read}`;
    check(`set${prop}(java.awt.${param})`, expr, setup);
    check(`get${prop}()`, expr, setup);
  }
  if (type === "Graphics") {
    const clip = "a.setClip(1,1,6,4);";
    check("create(int,int,int,int)", "a.create(2,1,3,2).getClipBounds().toString()");
    check("getClip()", "a.getClip().getBounds().toString()", clip);
    check("getClipRect()", "a.getClipRect().toString()", clip);
    check("getClipBounds()", "a.getClipBounds().toString()", clip);
    check(
      "getClipBounds(java.awt.Rectangle)",
      "a.getClipBounds(new java.awt.Rectangle()).toString()",
      clip
    );
    check(
      "setClip(java.awt.Shape)",
      "a.getClipBounds().toString()",
      `a.setClip(${rect});`
    );
    check("setClip(int,int,int,int)", "a.getClipBounds().toString()", clip);
    check(
      "clipRect(int,int,int,int)",
      "a.getClipBounds().toString()",
      clip + "a.clipRect(3,0,7,3);"
    );
    check(
      "create()",
      'a.getColor().getRGB()+"/"+b.getColor().getRGB()',
      `var b=a.create();b.setColor(${color});`
    );
    continue;
  }
  for (const name of ["scale", "shear", "translate"]) {
    check(
      name + "(double,double)",
      observe("b"),
      `a.${name}(3.5,2.5);var b=a.getTransform();`
    );
  }
  check("translate(int,int)", observe("b"), "a.translate(3,4);var b=a.getTransform();");
  for (const name of ["transform", "setTransform"]) {
    check(
      `${name}(${tx})`,
      observe("b"),
      `a.translate(2,1);a.${name}(${matrix});var b=a.getTransform();`
    );
  }
  check(
    "getTransform()",
    observe("b"),
    "a.translate(2,1);var c=a.getTransform();c.scale(7,8);var b=a.getTransform();"
  );
}
{
  const pts = "new int[]{1,9,5},new int[]{2,2,10},3";
  const { check, ctor, mutate } = family(
    "Polygon",
    `new java.awt.Polygon(${pts})`,
    "a.getBounds().toString()"
  );
  ctor("", "");
  ctor("int[],int[],int", pts);
  mutate("addPoint", "int,int", "-8,13");
  mutate("translate", "int,int", "7,-4");
  mutate("reset", "", "");
  check(
    "invalidate()",
    "a.getBounds().x",
    "a.getBounds();a.xpoints[0]=-6;a.invalidate();"
  );
  for (const name of ["getBounds", "getBounds2D", "getBoundingBox"]) {
    check(name + "()", `a.${name}().toString()`);
  }
  check("npoints", "a.npoints");
  check("xpoints", "a.xpoints[1]");
  check("ypoints", "a.ypoints[2]");
  for (const name of ["contains", "inside"]) {
    check(name + "(int,int)", `a.${name}(5,5)+"/"+a.${name}(1,8)`);
  }
  check("contains(double,double)", "a.contains(4.5,3.5)");
  check("contains(java.awt.Point)", "a.contains(new java.awt.Point(4,3))");
  check(
    "contains(java.awt.geom.Point2D)",
    "a.contains(new java.awt.geom.Point2D.Double(4,3))"
  );
}
{
  const p = "java.awt.geom.Point2D",
    c = "java.awt.Color";
  const args = `1f,3f,${color},7f,9f,new ${c}(123)`;
  const { check, ctor } = family(
    "GradientPaint",
    `new java.awt.GradientPaint(${args},true)`,
    '(int)a.getPoint1().getY()+"/"+(int)a.getPoint2().getX()+"/"+a.isCyclic()'
  );
  for (const suffix of ["", ",boolean"]) {
    const extra = suffix ? ",true" : "";
    ctor(`float,float,${c},float,float,${c}${suffix}`, args + extra);
    ctor(
      `${p},${c},${p},${c}${suffix}`,
      `${point},${color},new java.awt.Point(8,9),new ${c}(1)${extra}`
    );
  }
  for (const i of [1, 2]) {
    check(`getPoint${i}()`, `(int)a.getPoint${i}().getX()`);
    check(`getColor${i}()`, `a.getColor${i}().getRGB()`);
  }
  check("getTransparency()", "a.getTransparency()");
  check("isCyclic()", "a.isCyclic()");
}
{
  const { check, mutate } = family("geom.AffineTransform", matrix, observe("a"));
  function factory(name: string, params: string, args: string) {
    check(`${name}(${params})`, observe("a"), "", `${tx}.${name}(${args})`);
  }
  for (const name of ["getTranslateInstance", "getScaleInstance", "getShearInstance"]) {
    factory(name, "double,double", "3,-5");
  }
  factory("getQuadrantRotateInstance", "int", "-1");
  factory("getQuadrantRotateInstance", "int,double,double", "3,4,7");
  for (const args of ["0.75", "3,4", "1.25,2,7", "0,-5,3,7"]) {
    const params = args
      .split(",")
      .map(() => "double")
      .join(",");
    factory("getRotateInstance", params, args);
    for (const name of ["rotate", "setToRotation"]) {
      mutate(name, params, args);
    }
  }
}
