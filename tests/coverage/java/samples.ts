import fs from "node:fs";
import type { Case } from "./cases.ts";

export const samples: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.awt.image.",
  buf = pkg + "DataBuffer";
const component = "3,4,3,2,10,new int[]{1,0}";
for (const [type, args, alt] of [
  ["ComponentSampleModel", component, "3,4,3,1,5,new int[]{1,0},new int[]{0,0}"],
  ["PixelInterleavedSampleModel", component],
  ["BandedSampleModel", "3,4,3,2", "3,4,3,5,new int[]{1,0},new int[]{0,1}"],
  [
    "SinglePixelPackedSampleModel",
    "3,4,3,new int[]{240,15}",
    "3,4,3,6,new int[]{240,15}"
  ],
  ["MultiPixelPackedSampleModel", "0,4,3,4", "0,4,3,4,4,8"],
  ["SampleModel", component]
]) {
  const owner = pkg + type,
    abstract = type === "SampleModel",
    single = type === "MultiPixelPackedSampleModel",
    name = abstract ? pkg + "ComponentSampleModel" : owner;
  const base = `${abstract ? owner : "var"} m=new ${name}(${args});var b=m.createDataBuffer();`;
  const setup =
    base +
    `m.setPixels(0,0,2,2,new int[]{${single ? "1,2,3,4" : "1,2,3,4,5,6,7,8"}},b);`;
  function add(sig: string, expression: string, init = setup) {
    const api = owner + "." + sig;
    if (inventory.has(api)) {
      samples.push({
        api,
        id: "samples-" + api,
        section: "",
        batch: true,
        setup: init,
        expression
      });
    }
  }
  if (!abstract) {
    for (const a of [args, alt]) {
      if (a) {
        const sig = a
          .replace(/new int\[\]\{[^}]+\}/g, "int[]")
          .split(",")
          .map((x) => (x === "int[]" ? x : "int"))
          .join(",");
        add(
          `${type}(${sig})`,
          'm.getNumBands()+"/"+b.getNumBanks()+"/"+b.getSize()',
          `var m=new ${name}(${a});var b=m.createDataBuffer();`
        );
      }
    }
  }
  for (const f of [
    "getWidth",
    "getHeight",
    "getDataType",
    "getNumBands",
    "getTransferType",
    "getPixelStride",
    "getScanlineStride",
    "getNumDataElements",
    "getDataBitOffset",
    "getPixelBitStride"
  ]) {
    add(f + "()", `m.${f}()`);
  }
  for (const f of [
    "getSampleSize",
    "getBandOffsets",
    "getBankIndices",
    "getBitMasks",
    "getBitOffsets"
  ]) {
    add(f + "()", `m.${f}()[0]`);
  }
  add("getSampleSize(int)", "m.getSampleSize(0)");
  add("getOffset(int,int)", "m.getOffset(1,2)");
  add("getOffset(int,int,int)", "m.getOffset(1,2,1)");
  add("getBitOffset(int)", "m.getBitOffset(3)");
  add("createDataBuffer()", 'b.getNumBanks()+"/"+b.getSize()');
  add(
    "createSubsetSampleModel(int[])",
    's.getNumBands()+"/"+s.getSample(1,1,0,b)',
    setup + `var s=m.createSubsetSampleModel(new int[]{${single ? 0 : 1}});`
  );
  add(
    "createCompatibleSampleModel(int,int)",
    'c.getWidth()+"/"+c.getHeight()+"/"+c.getNumBands()+"/"+c.getSample(2,1,0,d)',
    setup +
      "var c=m.createCompatibleSampleModel(3,2);var d=c.createDataBuffer();c.setSample(2,1,0,11,d);"
  );
  for (const ext of ["", "Float", "Double"]) {
    add(`getSample${ext}(int,int,int,${buf})`, `(int)m.getSample${ext}(1,1,0,b)`);
  }
  for (const prim of ["int", "float", "double"]) {
    add(
      `setSample(int,int,int,${prim},${buf})`,
      'm.getSample(1,1,0,b)+"/"+m.getSample(0,1,0,b)',
      setup +
        `m.setSample(1,1,0,${prim === "float" ? "9.75f" : prim === "double" ? "9.75" : "9"},b);`
    );
    for (const [fn, coords, n] of [
      ["Pixel", "1,1", single ? 1 : 2],
      ["Pixels", "0,0,2,2", single ? 4 : 8],
      ["Samples", "0,0,2,2,0", 4]
    ] as const) {
      const p =
        coords
          .split(",")
          .map(() => "int")
          .join(",") +
        "," +
        prim +
        "[]," +
        buf;
      add(
        `get${fn}(${p})`,
        `(int)v[0]+"/"+(int)v[${n - 1}]`,
        setup + `var v=m.get${fn}(${coords},new ${prim}[${n}],b);`
      );
      add(
        `set${fn}(${p})`,
        'm.getSample(1,1,0,b)+"/"+m.getSample(0,0,0,b)',
        setup +
          `m.set${fn}(${coords},new ${prim}[]{${Array.from({ length: n }, (_, i) => 15 - i).join(",")}},b);`
      );
    }
  }
  for (const coords of ["1,1", "0,0,2,2"]) {
    const params =
      coords
        .split(",")
        .map(() => "int")
        .join(",") +
      ",java.lang.Object," +
      buf;
    const read = `var data=m.getDataElements(${coords},null,b);var other=m.createDataBuffer();m.setDataElements(${coords},data,other);`;
    for (const fn of ["get", "set"]) {
      add(
        `${fn}DataElements(${params})`,
        'm.getSample(1,1,0,other)+"/"+m.getSample(0,0,0,other)',
        setup + read
      );
    }
  }
}
