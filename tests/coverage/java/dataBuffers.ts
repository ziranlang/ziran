import type { Case } from "./cases.ts";

export const dataBuffers: Case[] = [];
const base = "java.awt.image.DataBuffer";
for (const suffix of ["Byte", "UShort", "Short", "Int", "Float", "Double", ""]) {
  const owner = base + suffix,
    type = suffix === "UShort" ? "short" : suffix.toLowerCase(),
    concrete = suffix ? owner : base + "Double",
    decl = suffix ? "var" : owner;
  const init = `${decl} b=new ${concrete}(4,2);b.setElem(1,-3);b.setElem(1,1,259);`;
  function add(sig: string, expr: string, setup = init) {
    const api = owner + "." + sig;
    dataBuffers.push({
      api,
      section: "",
      id: "image-" + api,
      expression: expr,
      batch: true,
      setup
    });
  }
  if (suffix) {
    const ctor = "DataBuffer" + suffix;
    add(
      ctor + "(int)",
      'b.getSize()+"/"+b.getNumBanks()+"/"+b.getElem(2)',
      `var b=new ${owner}(3);`
    );
    add(ctor + "(int,int)", 'b.getNumBanks()+"/"+b.getElem(1,1)');
    for (const offset of [false, true]) {
      add(
        `${ctor}(${type}[],int${offset ? ",int" : ""})`,
        'b.getElem(0)+"/"+(int)a[1]',
        `var a=new ${type}[]{1,2,3,4};var b=new ${owner}(a,2${offset ? ",1" : ""});b.setElem(1,7);`
      );
    }
    for (const offsets of [false, true]) {
      add(
        `${ctor}(${type}[][],int${offsets ? ",int[]" : ""})`,
        'b.getElem(0)+"/"+b.getElem(1,0)+"/"+(int)rows[1][1]',
        `${type}[][] rows={{1,2,3,4},{5,6,7,8}};var b=new ${owner}(rows,2${offsets ? ",new int[]{0,1}" : ""});b.setElem(1,0,15);`
      );
    }
    for (const [sig, call] of [
      ["getData()", "getData()"],
      ["getData(int)", "getData(1)"],
      ["getBankData()", "getBankData()[1]"]
    ]) {
      add(
        sig,
        '(int)a[1]+"/"+b.getElem(1,2)+"/"+b.getElem(2)',
        init + `var a=b.${call};a[2]=11;`
      );
    }
  } else {
    for (const name of ["getDataType", "getSize", "getNumBanks", "getOffset"]) {
      add(
        name + "()",
        `b.${name}()`,
        `${base} b=new ${base}Int(new int[]{1,2,3,4},2,1);`
      );
    }
    add("getOffsets()", "b.getOffsets()[0]", init + "var o=b.getOffsets();o[0]=4;");
    add(
      "getDataTypeSize(int)",
      `${base}.getDataTypeSize(1)+"/"+${base}.getDataTypeSize(5)`,
      ""
    );
  }
  for (const extra of suffix === "" || suffix === "Float" || suffix === "Double"
    ? ["", "Float", "Double"]
    : [""]) {
    for (const bank of [false, true]) {
      const args = bank ? "1,1" : "1",
        params = bank ? "int,int" : "int";
      add(
        `getElem${extra}(${params})`,
        `(int)(b.getElem${extra}(${args})*4)`,
        init + (extra ? `b.setElemDouble(${args},-5.75);` : "")
      );
      const value = extra === "Float" ? "7.25f" : extra === "Double" ? "-6.75" : "-259";
      add(
        `setElem${extra}(${params},${extra.toLowerCase() || "int"})`,
        `(int)(b.getElemDouble(${args})*4)`,
        init + `b.setElem${extra}(${args},${value});`
      );
    }
  }
}
