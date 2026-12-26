import type { Case } from "./cases.ts";

export const imageFilters: Case[] = [];
const pkg = "java.awt.image.",
  hints = "java.awt.RenderingHints",
  image = pkg + "BufferedImage",
  raster = pkg + "Raster",
  kernel = pkg + "Kernel",
  lookup = pkg + "LookupTable",
  tx = "java.awt.geom.AffineTransform",
  point = "java.awt.geom.Point2D";

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", init = setup) => {
    const api = owner + "." + sig;
    imageFilters.push({
      id: "image-filters-" + api,
      api,
      section: "",
      batch: true,
      setup: init + action,
      expression
    });
  };
}

const weights = "new float[]{1,0,0,0,0,0,0,0,0}",
  stencil = `new ${kernel}(3,3,${weights})`;
{
  const check = family(
    kernel,
    `var data=new float[]{2,3,4,5,6,7,8,9};var a=new ${kernel}(4,2,data);data[0]=90;`
  );
  check("Kernel(int,int,float[])", "(int)a.getKernelData(null)[0]");
  check("clone()", "a.clone()!=a");
  for (const op of ["getWidth", "getHeight", "getXOrigin", "getYOrigin"]) {
    check(`${op}()`, `a.${op}()`);
  }
  check(
    "getKernelData(float[])",
    '(out==b)+"/"+(int)b[7]+"/"+(int)b[8]',
    "var b=new float[9];var out=a.getKernelData(b);"
  );
}
for (const kind of ["byte", "short"]) {
  const name = kind === "byte" ? "ByteLookupTable" : "ShortLookupTable";
  const init = `var data=new ${kind}[]{3,10,-2,7};var a=new ${pkg}${name}(4,data);`;
  const check = family(pkg + name, init);
  check(`${name}(int,${kind}[])`, 'a.getOffset()+"/"+a.getNumComponents()');
  check("getTable()", "a.getTable()[0][2]", "data[2]=42;");
  for (const arg of ["int", kind]) {
    check(
      `lookupPixel(${arg}[],${arg}[])`,
      'b[0]+"/"+b[1]+"/"+b[2]',
      `var b=a.lookupPixel(new ${arg}[]{6,4,7},null);`
    );
  }
  if (kind === "byte") {
    const base = family(lookup, init + `${lookup} t=a;`);
    base("getOffset()", "t.getOffset()");
    base("getNumComponents()", "t.getNumComponents()");
    base("lookupPixel(int[],int[])", "t.lookupPixel(new int[]{5,4},null)[0]");
  }
}
const src = `var s=new ${image}(5,4,1);for(int y=0;y<4;y++)for(int x=0;x<5;x++)s.setRGB(x,y,(x+y*5)*65793);var r=s.getRaster();`;
const table = `new ${pkg}ByteLookupTable(0,new byte[]{3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22})`;
const matrix = `${tx}.getScaleInstance(2,2)`;
const key = hints + ".KEY_INTERPOLATION",
  bilinear = hints + ".VALUE_INTERPOLATION_BILINEAR",
  cubic = hints + ".VALUE_INTERPOLATION_BICUBIC";
const quality = `new ${hints}(${key},${bilinear})`;
for (const kind of [
  "RescaleOp",
  "LookupOp",
  "ConvolveOp",
  "AffineTransformOp",
  "RasterOp",
  "BufferedImageOp"
]) {
  const owner = pkg + kind;
  const affine = kind === "AffineTransformOp";
  const op = affine
    ? `new ${owner}(${matrix},2)`
    : kind === "ConvolveOp"
      ? `new ${owner}(${stencil},1,null)`
      : kind === "LookupOp"
        ? `new ${owner}(${table},null)`
        : `new ${pkg}RescaleOp(2f,3f,null)`;
  const check = family(owner, src + `${owner} a=${op};`);
  check(
    "getRenderingHints()",
    affine
      ? `a.getRenderingHints().get(${key})==${bilinear}`
      : "a.getRenderingHints()==null"
  );
  check(
    `getPoint2D(${point},${point})`,
    '(int)(p.getX()*4)+"/"+(int)(p.getY()*4)',
    `var p=a.getPoint2D(new ${point}.Double(1.5,-2.25),null);`
  );
  for (const isImage of [true, false]) {
    if (kind === (isImage ? "RasterOp" : "BufferedImageOp")) {
      continue;
    }
    const arg = isImage ? image : raster,
      source = isImage ? "s" : "r";
    check(
      `getBounds2D(${arg})`,
      '(int)b.getX()+"/"+(int)b.getY()+"/"+(int)b.getWidth()+"/"+(int)b.getHeight()',
      `var b=a.getBounds2D(${isImage ? "s" : "r.createTranslatedChild(5,8)"});`
    );
    check(
      isImage
        ? `createCompatibleDestImage(${image},${pkg}ColorModel)`
        : `createCompatibleDestRaster(${raster})`,
      'd.getWidth()+"/"+d.getHeight()',
      `var d=a.${isImage ? "createCompatibleDestImage(s,null)" : "createCompatibleDestRaster(r)"};`
    );
    const observe = isImage
      ? '(d.getRGB(1,1)&255)+"/"+(d.getRGB(3,3)&255)'
      : 'd.getSample(1,1,0)+"/"+d.getSample(3,3,0)';
    check(
      `filter(${arg},${isImage ? image : pkg + "WritableRaster"})`,
      observe,
      `var d=a.filter(${source},null);`
    );
  }
  if (affine) {
    check(`${kind}(${tx},int)`, "a.getInterpolationType()");
    check(
      `${kind}(${tx},${hints})`,
      "a.getInterpolationType()",
      "",
      `var a=new ${owner}(${matrix},${quality});`
    );
    check(
      "getTransform()",
      "(int)a.getTransform().getScaleX()",
      "a.getTransform().setToIdentity();"
    );
    check("getInterpolationType()", "a.getInterpolationType()");
  }
  if (kind === "LookupOp") {
    check(`${kind}(${lookup},${hints})`, "a.getTable().getNumComponents()");
    check("getTable()", "a.getTable().lookupPixel(new int[]{3},null)[0]");
  }
  if (kind === "ConvolveOp") {
    check(
      `${kind}(${kernel})`,
      "a.getEdgeCondition()",
      "",
      `var a=new ${owner}(${stencil});`
    );
    check(`${kind}(${kernel},int,${hints})`, "a.getEdgeCondition()");
    check("getEdgeCondition()", "a.getEdgeCondition()");
    check("getKernel()", "(int)a.getKernel().getKernelData(null)[0]");
  }
  if (kind === "RescaleOp") {
    const multi = `var f=new float[]{2,3,4};var a=new ${owner}(f,new float[]{-1,0,5},null);f[0]=7;`;
    check(`${kind}(float,float,${hints})`, "a.getNumFactors()");
    check(
      `${kind}(float[],float[],${hints})`,
      "(int)a.getScaleFactors(null)[0]",
      "",
      multi
    );
    check("getNumFactors()", "a.getNumFactors()", "", multi);
    for (const op of ["getScaleFactors", "getOffsets"]) {
      check(
        `${op}(float[])`,
        '(int)b[0]+"/"+(int)b[1]',
        `var b=a.${op}(new float[2]);`,
        multi
      );
    }
  }
}
{
  const check = family(hints, `var a=${quality};`);
  check(`RenderingHints(${hints}.Key,java.lang.Object)`, `a.get(${key})==${bilinear}`);
  check(
    "RenderingHints(java.util.Map)",
    "a.isEmpty()",
    "",
    `var a=new ${hints}(null);`
  );
  check("size()", "a.size()");
  check("isEmpty()", "a.isEmpty()");
  check("clone()", "a.clone()!=a&&a.equals(a.clone())");
  check("equals(java.lang.Object)", `a.equals(${quality})`);
  check("containsKey(java.lang.Object)", `a.containsKey(${key})`);
  check("containsValue(java.lang.Object)", `a.containsValue(${bilinear})`);
  check("get(java.lang.Object)", `a.get(${key})==${bilinear}`);
  check("clear()", "a.isEmpty()", "a.clear();");
  check("remove(java.lang.Object)", `a.remove(${key})==${bilinear}&&a.isEmpty()`);
  check(
    "put(java.lang.Object,java.lang.Object)",
    `a.put(${key},${cubic})==${bilinear}&&a.get(${key})==${cubic}`
  );
  for (const op of ["add", "putAll"]) {
    check(
      `${op}(${op === "add" ? hints : "java.util.Map"})`,
      "a.size()",
      `a.${op}(new ${hints}(${hints}.KEY_RENDERING,${hints}.VALUE_RENDER_QUALITY));`
    );
  }
  const groups = [
    ["INTERPOLATION", "INTERPOLATION", "NEAREST_NEIGHBOR BILINEAR BICUBIC"],
    ["RENDERING", "RENDER", "DEFAULT SPEED QUALITY"],
    ["ANTIALIASING", "ANTIALIAS", "DEFAULT ON OFF"],
    ["ALPHA_INTERPOLATION", "ALPHA_INTERPOLATION", "DEFAULT SPEED QUALITY"],
    ["COLOR_RENDERING", "COLOR_RENDER", "DEFAULT SPEED QUALITY"],
    ["DITHERING", "DITHER", "DEFAULT ENABLE DISABLE"],
    ["FRACTIONALMETRICS", "FRACTIONALMETRICS", "DEFAULT ON OFF"],
    ["STROKE_CONTROL", "STROKE", "DEFAULT NORMALIZE PURE"],
    ["RESOLUTION_VARIANT", "RESOLUTION_VARIANT", "BASE DEFAULT DPI_FIT SIZE_FIT"],
    [
      "TEXT_ANTIALIASING",
      "TEXT_ANTIALIAS",
      "DEFAULT GASP LCD_HBGR LCD_HRGB LCD_VBGR LCD_VRGB OFF ON"
    ]
  ];
  for (const [group, prefix, names] of groups) {
    const k = `${hints}.KEY_${group}`;
    const other = group === "INTERPOLATION" ? `${hints}.VALUE_RENDER_SPEED` : bilinear;
    check("KEY_" + group, `!${k}.isCompatibleValue(${other})`);
    for (const name of names.split(" ")) {
      const field = `VALUE_${prefix}_${name}`;
      check(field, `${k}.isCompatibleValue(${hints}.${field})`);
    }
  }
  check(
    "KEY_TEXT_LCD_CONTRAST",
    `${hints}.KEY_TEXT_LCD_CONTRAST.isCompatibleValue(150)`
  );
  family(hints + ".Key", "")(
    "isCompatibleValue(java.lang.Object)",
    `${key}.isCompatibleValue(${bilinear})&&!${key}.isCompatibleValue(${hints}.VALUE_RENDER_SPEED)`
  );
}
