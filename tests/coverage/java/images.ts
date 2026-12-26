import fs from "node:fs";
import type { Case } from "./cases.ts";

export const images: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.awt.image.",
  direct = pkg + "DirectColorModel",
  color = pkg + "ColorModel",
  packed = pkg + "PackedColorModel",
  image = pkg + "BufferedImage",
  r = pkg + "Raster",
  w = pkg + "WritableRaster",
  sm = pkg + "SampleModel",
  observer = pkg + "ImageObserver";
const masks = "32,16711680,65280,255,-16777216",
  pixel = "2131899478",
  rgb = `new ${direct}(${masks})`;

function add(api: string, setup: string, expression: string) {
  if (inventory.has(api)) {
    images.push({
      id: "image-color-" + api,
      api,
      section: "",
      batch: true,
      setup,
      expression
    });
  }
}

for (const owner of [direct, color, packed]) {
  const base = `${owner} c=${rgb};var r=c.createCompatibleWritableRaster(4,3);r.setDataElements(1,1,c.getDataElements(${pixel},null));`;
  function check(sig: string, expr: string, prep = "") {
    add(owner + "." + sig, base + prep, expr);
  }
  for (const name of [
    "getPixelSize",
    "getNumComponents",
    "getNumColorComponents",
    "hasAlpha",
    "isAlphaPremultiplied",
    "getTransparency",
    "getTransferType",
    "getRedMask",
    "getGreenMask",
    "getBlueMask",
    "getAlphaMask",
    "toString"
  ]) {
    check(name + "()", `c.${name}()`);
  }
  check("getMask(int)", "c.getMask(1)");
  check("getMasks()", "c.getMasks()[3]");
  check("getComponentSize(int)", "c.getComponentSize(2)");
  check("getComponentSize()", "c.getComponentSize()[3]");
  check(
    "equals(java.lang.Object)",
    `c.equals(${rgb})+"/"+c.equals(new ${direct}(16,63488,2016,31))`
  );
  check("createCompatibleWritableRaster(int,int)", 'r.getNumBands()+"/"+r.getWidth()');
  check(
    "createCompatibleSampleModel(int,int)",
    "c.createCompatibleSampleModel(3,2).getSampleSize(1)"
  );
  check(
    `isCompatibleRaster(${r})`,
    'c.isCompatibleRaster(r)+"/"+c.isCompatibleRaster(b)',
    `var b=${r}.createBandedRaster(3,4,3,4,null);`
  );
  check(
    `isCompatibleSampleModel(${sm})`,
    "c.isCompatibleSampleModel(r.getSampleModel())"
  );
  check(`getAlphaRaster(${w})`, "c.getAlphaRaster(r).getSample(1,1,0)");
  for (const [kind, arg] of [
    ["int", pixel],
    ["java.lang.Object", "r.getDataElements(1,1,null)"]
  ]) {
    for (const fn of ["getRed", "getGreen", "getBlue", "getAlpha", "getRGB"]) {
      check(`${fn}(${kind})`, `c.${fn}(${arg})`);
    }
    check(
      `getComponents(${kind},int[],int)`,
      'v[2]+"/"+v[5]',
      `var v=c.getComponents(${arg},new int[6],2);`
    );
  }
  check("getDataElement(int[],int)", "c.getDataElement(new int[]{0,18,52,86,127},1)");
  check(
    "getDataElements(int,java.lang.Object)",
    `c.getRGB(c.getDataElements(${pixel},null))`
  );
  check(
    "getDataElements(int[],int,java.lang.Object)",
    "c.getRGB(c.getDataElements(new int[]{0,18,52,86,127},1,null))"
  );
}
add(color + ".getRGBdefault()", "", `${color}.getRGBdefault().getPixelSize()`);
add(
  direct + ".DirectColorModel(int,int,int,int)",
  "",
  `new ${direct}(16,63488,2016,31).getRGB(4001)`
);
add(direct + ".DirectColorModel(int,int,int,int,int)", "", `${rgb}.getAlpha(${pixel})`);
const basic = `var a=new ${image}(4,3,2);a.setRGB(1,1,${pixel});`;
for (const owner of [
  image,
  pkg + "RenderedImage",
  pkg + "WritableRenderedImage",
  "java.awt.Image"
]) {
  function check(sig: string, expr: string, prep = "") {
    add(owner + "." + sig, basic + `${owner} b=a;` + prep, expr);
  }
  for (const fn of [
    "getType",
    "getTransparency",
    "getWidth",
    "getHeight",
    "getMinX",
    "getMinY",
    "getMinTileX",
    "getMinTileY",
    "getNumXTiles",
    "getNumYTiles",
    "getTileWidth",
    "getTileHeight",
    "getTileGridXOffset",
    "getTileGridYOffset",
    "hasTileWriters",
    "isAlphaPremultiplied"
  ]) {
    check(fn + "()", `b.${fn}()`);
  }
  for (const fn of ["getWidth", "getHeight"]) {
    check(`${fn}(${observer})`, `b.${fn}(null)`);
  }
  check("getColorModel()", "b.getColorModel().getPixelSize()");
  check("getRaster()", "b.getRaster().getSample(1,1,2)");
  check("getAlphaRaster()", "b.getAlphaRaster().getSample(1,1,0)");
  check("getSampleModel()", "b.getSampleModel().getNumBands()");
  check("getTile(int,int)", "b.getTile(0,0).getSample(1,1,1)");
  check("isTileWritable(int,int)", "b.isTileWritable(0,0)");
  check(
    "getWritableTile(int,int)",
    "a.getRGB(1,1)",
    "b.getWritableTile(0,0).setSample(1,1,2,33);"
  );
  check("getData()", "v.getSample(1,1,1)", "var v=b.getData();a.setRGB(1,1,0);");
  check(
    `copyData(${w})`,
    "v.getSample(1,1,1)",
    "var v=b.copyData(null);a.setRGB(1,1,0);"
  );
  check(
    `setData(${r})`,
    "a.getRGB(2,1)",
    "var v=a.getRaster().createWritableTranslatedChild(1,0);b.setData(v);"
  );
  check("getAccelerationPriority()", "(int)(b.getAccelerationPriority()*100)");
  check(
    "setAccelerationPriority(float)",
    "(int)(b.getAccelerationPriority()*100)",
    "b.setAccelerationPriority(0.75f);"
  );
}

function test(sig: string, expr: string, prep = "") {
  add(image + "." + sig, basic + prep, expr);
}

test("BufferedImage(int,int,int)", 'a.getWidth()+"/"+a.getRGB(1,1)');
test(
  `BufferedImage(${color},${w},boolean,java.util.Hashtable)`,
  "b.getRGB(1,1)",
  `var b=new ${image}(a.getColorModel(),a.getRaster(),false,null);`
);
test(
  "getSubimage(int,int,int,int)",
  "a.getRGB(2,2)",
  "var b=a.getSubimage(1,1,2,2);b.setRGB(1,1,12345);"
);
test("getRGB(int,int)", "a.getRGB(1,1)");
test("setRGB(int,int,int)", "a.getRaster().getSample(1,1,0)");
const bulk =
  "a.setRGB(1,0,2,2,new int[]{0,1,2,3,4,5},1,3);var v=a.getRGB(1,0,2,2,null,1,4);";
for (const fn of ["getRGB", "setRGB"]) {
  test(fn + "(int,int,int,int,int[],int,int)", 'v[1]+"/"+v[6]+"/"+v.length', bulk);
}
