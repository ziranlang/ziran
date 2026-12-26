import type { Case } from "./cases.ts";

export const rasters: Case[] = [];
const pkg = "java.awt.image.",
  r = pkg + "Raster",
  w = pkg + "WritableRaster",
  db = pkg + "DataBuffer",
  sm = pkg + "SampleModel",
  point = "java.awt.Point",
  src = `var a=${r}.createBandedRaster(3,4,3,2,null);a.setPixels(0,0,2,2,new int[]{1,2,3,4,5,6,7,8});`,
  child = src + "var c=a.createWritableChild(1,0,2,2,5,8,new int[]{1,0});";

function add(sig: string, expression: string, setup = src, owner = r) {
  const api = owner + "." + sig;
  rasters.push({
    api,
    id: "raster-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const data = `new ${db}Int(20,2)`,
  model = `new ${pkg}BandedSampleModel(3,4,3,2)`;
for (const [method, args, sig] of [
  ["createBandedRaster", "3,4,3,2", "int,int,int,int"],
  [
    "createBandedRaster",
    "3,4,3,5,new int[]{1,0},new int[]{0,1}",
    "int,int,int,int,int[],int[]"
  ],
  [
    "createBandedRaster",
    data + ",4,3,5,new int[]{1,0},new int[]{0,1}",
    db + ",int,int,int,int[],int[]"
  ],
  ["createInterleavedRaster", "0,4,3,2", "int,int,int,int"],
  ["createInterleavedRaster", "0,4,3,10,2,new int[]{1,0}", "int,int,int,int,int,int[]"],
  [
    "createInterleavedRaster",
    `new ${db}Byte(32),4,3,10,2,new int[]{1,0}`,
    db + ",int,int,int,int,int[]"
  ],
  ["createPackedRaster", "3,4,3,3,4", "int,int,int,int,int"],
  ["createPackedRaster", "3,4,3,new int[]{240,15}", "int,int,int,int[]"],
  [
    "createPackedRaster",
    `new ${db}Int(20),4,3,5,new int[]{240,15}`,
    db + ",int,int,int,int[]"
  ],
  ["createPackedRaster", `new ${db}Byte(20),4,3,4`, db + ",int,int,int"],
  ["createWritableRaster", model, sm],
  ["createWritableRaster", model + "," + data, sm + "," + db],
  ["createRaster", model + "," + data, sm + "," + db]
]) {
  add(
    `${method}(${sig},${point})`,
    'b.getNumBands()+"/"+b.getNumDataElements()+"/"+b.getTransferType()+"/"+b.getSample(1,1,0)',
    `var b=${r}.${method}(${args},null);` +
      (method === "createRaster"
        ? "b.getDataBuffer().setElem(5,7);"
        : "b.setSample(1,1,0,9);")
  );
}
for (const name of [
  "getWidth",
  "getHeight",
  "getMinX",
  "getMinY",
  "getSampleModelTranslateX",
  "getSampleModelTranslateY",
  "getNumBands",
  "getNumDataElements",
  "getTransferType"
]) {
  add(name + "()", `c.${name}()`, child);
}
add("getSampleModel()", "c.getSampleModel().getWidth()", child);
add("getDataBuffer()", "c.getDataBuffer()==a.getDataBuffer()", child);
for (const write of [false, true]) {
  const owner = write ? w : r,
    stem = write ? "createWritable" : "create";
  add(
    (write ? "getWritableParent" : "getParent") + "()",
    `c.${write ? "getWritableParent" : "getParent"}()==a`,
    child,
    owner
  );
  add(
    stem + "Child(int,int,int,int,int,int,int[])",
    "c.getSample(5,9,0)",
    src + `var c=a.${stem}Child(1,0,2,2,5,8,new int[]{1,0});a.setSample(1,1,1,19);`,
    owner
  );
  add(
    stem + "TranslatedChild(int,int)",
    "c.getSample(-2,7,1)",
    src + `var c=a.${stem}TranslatedChild(-3,6);`,
    owner
  );
}
for (const args of ["", "6,7", "4,5,6,7"]) {
  add(
    `createCompatibleWritableRaster(${
      args
        ? args
            .split(",")
            .map(() => "int")
            .join(",")
        : ""
    })`,
    'c.getWidth()+"/"+c.getHeight()+"/"+c.getMinX()+"/"+c.getSample(c.getMinX(),c.getMinY(),0)',
    src + `var c=a.createCompatibleWritableRaster(${args});`
  );
}
for (const suffix of ["", "Float", "Double"]) {
  add(`getSample${suffix}(int,int,int)`, `(int)c.getSample${suffix}(5,9,0)`, child);
}
for (const type of ["int", "float", "double"]) {
  add(
    `setSample(int,int,int,${type})`,
    "a.getSample(1,1,1)",
    child +
      `c.setSample(5,9,0,${type === "int" ? "11" : type === "float" ? "12.75f" : "13.5"});`,
    w
  );
  for (const [fn, coords, n] of [
    ["Pixel", "1,1", 2],
    ["Pixels", "0,0,2,2", 8],
    ["Samples", "0,0,2,2,1", 4]
  ] as const) {
    const params =
      coords
        .split(",")
        .map(() => "int")
        .join(",") +
      "," +
      type +
      "[]";
    add(
      `get${fn}(${params})`,
      `(int)v[0]+"/"+(int)v[${n - 1}]`,
      src + `var v=a.get${fn}(${coords},new ${type}[${n}]);`
    );
    add(
      `set${fn}(${params})`,
      'a.getSample(1,1,1)+"/"+a.getSample(0,0,1)',
      src +
        `a.set${fn}(${coords},new ${type}[]{${Array.from({ length: n }, (_, i) => 20 - i).join(",")}});`,
      w
    );
  }
}
for (const coords of ["1,1", "0,0,2,2"]) {
  const params =
    coords
      .split(",")
      .map(() => "int")
      .join(",") + ",java.lang.Object";
  const copy =
    src +
    `var v=a.getDataElements(${coords},null);var b=a.createCompatibleWritableRaster();b.setDataElements(${coords},v);`;
  for (const f of ["get", "set"]) {
    add(
      `${f}DataElements(${params})`,
      'b.getSample(1,1,1)+"/"+b.getSample(0,0,0)',
      copy,
      f === "get" ? r : w
    );
  }
}
for (const fn of ["setDataElements", "setRect"]) {
  add(
    `${fn}(int,int,${r})`,
    "b.getSample(2,2,1)",
    src +
      `var b=a.createCompatibleWritableRaster(${fn === "setRect" ? "3,3" : "5,4"});b.${fn}(1,1,a);`,
    w
  );
}
add(
  `setRect(${r})`,
  "b.getSample(1,1,1)",
  src + "var b=a.createCompatibleWritableRaster();b.setRect(a);",
  w
);
