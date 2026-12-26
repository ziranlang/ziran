import type { Case } from "./cases.ts";

export const palettes: Case[] = [];
const p = "java.awt.image.",
  owner = p + "IndexColorModel",
  ctor = "new " + owner,
  channels = "new byte[]{10,21,30},new byte[]{41,52,63},new byte[]{72,83,94}",
  alpha = "new byte[]{-1,0,100}",
  rgba = "new byte[]{0,10,41,72,-1,21,52,83,0,30,63,94,100}",
  args = `2,3,${channels},${alpha}`,
  init = `var c=${ctor}(${args});`,
  raster = "var r=c.createCompatibleWritableRaster(4,3);r.setSample(1,1,0,2);";

function check(sig: string, expr: string, body = "", pre = init) {
  const api = owner + "." + sig;
  palettes.push({
    api,
    id: "palette-" + api,
    batch: true,
    section: "",
    setup: pre + body,
    expression: expr
  });
}

for (const [sig, params] of [
  ["byte[],byte[],byte[]", channels],
  ["byte[],byte[],byte[],byte[]", channels + "," + alpha],
  ["byte[],byte[],byte[],int", channels + ",1"],
  ["byte[],int,boolean", rgba + ",1,true"],
  ["byte[],int,boolean,int", rgba + ",1,true,2"],
  ["int[],int,boolean,int,int", "new int[]{0,-65536,-16711936,-16776961},1,true,1,0"]
]) {
  check(
    `IndexColorModel(int,int,${sig})`,
    'c.getRGB(0)+"/"+c.getRGB(1)+"/"+c.getRGB(2)',
    "",
    `var c=${ctor}(2,3,${params});`
  );
}
for (const method of ["Red", "Blue", "Green", "Alpha", "RGB"]) {
  check("get" + method + "(int)", `c.get${method}(2)`);
  const t = method === "RGB" ? "int" : "byte";
  check(
    `get${method}s(${t}[])`,
    'a[0]+"/"+a[1]+"/"+a[2]',
    `${t}[] a=new ${t}[3];c.get${method}s(a);`
  );
}
for (const method of [
  "getMapSize",
  "getTransparency",
  "getTransparentPixel",
  "isValid"
]) {
  check(method + "()", `c.${method}()`);
}
check("isValid(int)", 'c.isValid(1)+"/"+c.isValid(3)');
check("getComponentSize()", 'a.length+"/"+a[2]', "var a=c.getComponentSize();");
check(
  "equals(java.lang.Object)",
  `c.equals(${ctor}(${args}))+"/"+c.equals(${ctor}(2,3,${channels}))`
);
for (const [t, val] of [
  ["int", "2"],
  ["java.lang.Object", "new byte[]{2}"]
]) {
  check(
    `getComponents(${t},int[],int)`,
    'a[1]+"/"+a[2]+"/"+a[3]+"/"+a[4]',
    `var a=c.getComponents(${val},new int[5],1);`
  );
}
const a = "new int[]{0,30,63,94,100}";
check("getDataElement(int[],int)", `c.getDataElement(${a},1)`);
check(
  "getDataElements(int[],int,java.lang.Object)",
  "d[0]",
  `byte[] d=new byte[1];c.getDataElements(${a},1,d);`
);
check(
  "getDataElements(int,java.lang.Object)",
  "d[0]",
  "byte[] d=new byte[1];c.getDataElements(c.getRGB(2),d);"
);
check(
  "createCompatibleSampleModel(int,int)",
  "c.createCompatibleSampleModel(5,4).getSampleSize(0)"
);
check("createCompatibleWritableRaster(int,int)", "r.getSample(1,1,0)", raster);
check(`isCompatibleRaster(${p}Raster)`, "c.isCompatibleRaster(r)", raster);
check(
  `isCompatibleSampleModel(${p}SampleModel)`,
  "c.isCompatibleSampleModel(r.getSampleModel())",
  raster
);
check(
  `convertToIntDiscrete(${p}Raster,boolean)`,
  "c.convertToIntDiscrete(r,true).getRGB(1,1)",
  raster
);
