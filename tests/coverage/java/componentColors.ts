import type { Case } from "./cases.ts";

export const componentColors: Case[] = [];
const pkg = "java.awt.image.",
  owner = pkg + "ComponentColorModel",
  space = "java.awt.color.ColorSpace",
  model = pkg + "ColorModel",
  rgb = `var s=${space}.getInstance(1000);`,
  ctor = `new ${owner}(s,true,false,3,0)`,
  init = rgb + `var c=${ctor};`,
  pixel = "new byte[]{32,64,96,-128}",
  ints = "new int[]{32,64,96,128}",
  raster =
    "var r=c.createCompatibleWritableRaster(3,2);r.setPixel(1,1,new int[]{32,64,96,128});";

function check(k: string, sig: string, expr: string, body = "", pre = init) {
  const api = k + "." + sig;
  componentColors.push({
    api,
    id: "component-color-" + api,
    section: "",
    batch: true,
    setup: pre + body,
    expression: expr
  });
}

for (const [sig, expr] of [
  ["getInstance(int)", `s==${space}.getInstance(1000)`],
  ["getName(int)", "s.getName(1)"],
  ["getNumComponents()", "s.getNumComponents()"],
  ["getType()", "s.getType()"],
  ["getMaxValue(int)", "(int)s.getMaxValue(2)"],
  ["getMinValue(int)", "(int)s.getMinValue(1)"],
  ["isCS_sRGB()", "s.isCS_sRGB()"]
]) {
  check(space, sig, expr, "", rgb);
}
check(model, "getColorSpace()", "a.getColorSpace()==s", `${model} a=c;`);
check(
  owner,
  `ComponentColorModel(${space},boolean,boolean,int,int)`,
  'c.getPixelSize()+"/"+c.getNumComponents()'
);
check(
  owner,
  `ComponentColorModel(${space},int[],boolean,boolean,int,int)`,
  'c.getPixelSize()+"/"+c.getComponentSize(1)',
  `var c=new ${owner}(s,new int[]{5,6,5},false,false,1,0);`,
  rgb
);
for (const m of ["Red", "Green", "Blue", "Alpha", "RGB"]) {
  check(owner, `get${m}(java.lang.Object)`, `c.get${m}(${pixel})`);
  check(
    owner,
    `get${m}(int)`,
    "rejected",
    `boolean rejected=false;try{c.get${m}(1);}catch(IllegalArgumentException e){rejected=true;}`
  );
}
check(
  owner,
  "getComponents(java.lang.Object,int[],int)",
  'v[1]+"/"+v[4]',
  `var v=c.getComponents(${pixel},new int[5],1);`
);
check(
  owner,
  "getComponents(int,int[],int)",
  "rejected",
  "boolean rejected=false;try{c.getComponents(1,null,0);}catch(IllegalArgumentException e){rejected=true;}"
);
check(
  owner,
  "getDataElements(int[],int,java.lang.Object)",
  'd[0]+"/"+d[3]',
  `byte[] d=new byte[4];c.getDataElements(${ints},0,d);`
);
check(
  owner,
  "getDataElements(int,java.lang.Object)",
  'd[1]+"/"+d[3]',
  "byte[] d=new byte[4];c.getDataElements(-2145370016,d);"
);
for (const k of [model, owner]) {
  const pre = rgb + `${k} c=${ctor};`;
  for (const [type, v] of [
    ["int[],int", ints + ",0"],
    ["java.lang.Object", pixel]
  ]) {
    check(
      k,
      `getNormalizedComponents(${type},float[],int)`,
      '(int)(a[0]*255)+"/"+(int)(a[3]*255)',
      `var a=c.getNormalizedComponents(${v},null,0);`,
      pre
    );
  }
  check(
    k,
    "getUnnormalizedComponents(float[],int,int[],int)",
    'a[0]+"/"+a[2]+"/"+a[3]',
    "var a=c.getUnnormalizedComponents(new float[]{0.5f,1.0f,0.25f,0.75f},0,null,0);",
    pre
  );
  check(
    k,
    `coerceData(${pkg}WritableRaster,boolean)`,
    'b.isAlphaPremultiplied()+"/"+r.getSample(1,1,0)+"/"+r.getSample(1,1,3)',
    raster + "var b=c.coerceData(r,true);",
    pre
  );
}
check(
  owner,
  "equals(java.lang.Object)",
  `c.equals(${ctor})+"/"+c.equals(new ${owner}(s,false,false,1,0))`
);
check(
  owner,
  "createCompatibleSampleModel(int,int)",
  "c.createCompatibleSampleModel(4,5).getNumBands()"
);
check(owner, "createCompatibleWritableRaster(int,int)", "r.getSample(1,1,3)", raster);
check(
  owner,
  `getAlphaRaster(${pkg}WritableRaster)`,
  "c.getAlphaRaster(r).getSample(1,1,0)",
  raster
);
check(owner, `isCompatibleRaster(${pkg}Raster)`, "c.isCompatibleRaster(r)", raster);
check(
  owner,
  `isCompatibleSampleModel(${pkg}SampleModel)`,
  "c.isCompatibleSampleModel(r.getSampleModel())",
  raster
);
