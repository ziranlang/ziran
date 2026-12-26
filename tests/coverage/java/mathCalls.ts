import type { Case } from "./cases.ts";

export const mathCalls: Case[] = [];
// Keep arithmetic observable. Round transcendental results only at the final
// comparison because the JDK and host libraries can differ by one ulp.
for (const owner of ["Math", "StrictMath"]) {
  function test(sig: string, args: string, observe = (x: string) => x, setup = "") {
    const api = `java.lang.${owner}.${sig}`;
    const method = sig.split("(")[0];
    const expression = observe(`${owner}.${method}(${args})`);
    mathCalls.push({
      section: "",
      id: "math-" + api,
      api,
      setup,
      batch: true,
      expression
    });
  }
  for (const name of [
    "abs",
    "absExact",
    "negateExact",
    "incrementExact",
    "decrementExact"
  ]) {
    test(`${name}(long)`, "-4294967297L");
  }
  for (const name of ["addExact", "subtractExact", "max", "min"]) {
    test(`${name}(long,long)`, "4294967297L,-8589934593L");
  }
  for (const name of ["floorDiv", "ceilDiv", "floorMod", "ceilMod", "multiplyExact"]) {
    test(`${name}(long,int)`, "-4294967301L,17");
    test(
      `${name}(long,long)`,
      name === "multiplyExact"
        ? "2147483649L,-1048575L"
        : "9007199254740991L,-4294967301L"
    );
  }
  for (const name of ["divideExact", "floorDivExact", "ceilDivExact"]) {
    test(`${name}(long,long)`, "-9007199254740991L,17L");
  }
  test("multiplyHigh(long,long)", "-9007199254740991L,4294967301L");
  test("unsignedMultiplyHigh(long,long)", "-8589934593L,4294967301L");
  test("clamp(long,long,long)", "9007199254740991L,-8589934593L,4294967301L");
  const sample = (call: string) => `(int)(1000000.0*${call})`;
  for (const [name, arg] of Object.entries({
    absExact: "-17",
    negateExact: "-32",
    incrementExact: "-2",
    decrementExact: "-100",
    addExact: "13,-81",
    subtractExact: "14,-50",
    multiplyExact: "-912,31234",
    divideExact: "-19,4",
    floorDiv: "-19,4",
    floorMod: "-19,4",
    ceilDiv: "19,-4",
    ceilMod: "-19,-4",
    ceilDivExact: "-19,4",
    floorDivExact: "19,-4"
  })) {
    const signature = name + "(" + (arg.includes(",") ? "int,int" : "int") + ")";
    if (name.endsWith("Exact")) {
      const fail: Record<string, string> = {
        absExact: "Integer.MIN_VALUE",
        negateExact: "Integer.MIN_VALUE",
        incrementExact: "Integer.MAX_VALUE",
        decrementExact: "Integer.MIN_VALUE",
        addExact: "Integer.MAX_VALUE,1",
        subtractExact: "Integer.MIN_VALUE,1",
        multiplyExact: "100000,100000",
        divideExact: "Integer.MIN_VALUE,-1",
        ceilDivExact: "5,0",
        floorDivExact: "5,0"
      };
      test(
        signature,
        arg,
        (x) => `failed?${x}:0`,
        `boolean failed=false;try{${owner}.${name}(${fail[name]});}catch(ArithmeticException ex){failed=true;}`
      );
    } else {
      test(signature, arg);
    }
  }
  test("toIntExact(long)", "-9302L");
  test("multiplyFull(int,int)", "2147483647,-2147483647");
  test("clamp(long,int,int)", "4294967297L,3,11");
  for (const kind of ["int", "float", "double"]) {
    const x = kind === "int" ? "-19" : kind === "float" ? "-19.25f" : "-19.25";
    const y = kind === "int" ? "-31" : kind === "float" ? "-31.5f" : "-31.5";
    test(`abs(${kind})`, x);
    for (const op of ["min", "max"]) {
      test(`${op}(${kind},${kind})`, x + "," + y);
    }
    if (kind === "int") {
      continue;
    }
    const f = kind === "float",
      suffix = f ? "f" : "";
    test(`clamp(${kind},${kind},${kind})`, `${x},${y},-20.5${suffix}`);
    test(`copySign(${kind},${kind})`, `2.5${suffix},-0.0${suffix}`);
    test(`signum(${kind})`, x);
    test(`round(${kind})`, `-3.5${suffix}`);
    test(`scalb(${kind},int)`, x + ",-2", sample);
    test(`getExponent(${kind})`, x);
    const scale = f ? "8388608.0" : "4503599627370496.0";
    test(`ulp(${kind})`, `1.5${suffix}`, (call) => `(int)(${call}*${scale})`);
    test(
      `nextDown(${kind})`,
      `1.0${suffix}`,
      (call) => `(int)((1.0-${call})*2.0*${scale})`
    );
    test(`nextUp(${kind})`, `1.0${suffix}`, (call) => `(int)((${call}-1.0)*${scale})`);
    test(
      `nextAfter(${kind},double)`,
      `-1.0${suffix},0.0`,
      (call) => `(int)((${call}+1.0)*2.0*${scale})`
    );
  }
  for (const [name, input] of Object.entries({
    acos: "-0.2",
    asin: "0.625",
    atan: "-2.0",
    cbrt: "-13.75",
    ceil: "-3.25",
    cos: "0.9",
    cosh: "1.25",
    exp: "-0.875",
    expm1: "-0.125",
    floor: "-3.25",
    log: "7.5",
    log10: "25.0",
    log1p: "0.0025",
    rint: "-2.5",
    sin: "-0.875",
    sinh: "0.5",
    sqrt: "7.0",
    tan: "0.5",
    tanh: "-0.25",
    toDegrees: "0.125",
    toRadians: "33.0"
  })) {
    test(`${name}(double)`, input, sample);
  }
  for (const [name, args] of Object.entries({
    atan2: "0.25,-1.5",
    hypot: "-4.5,3.5",
    pow: "1.25,3.5",
    IEEEremainder: "7.0,2.0"
  })) {
    test(`${name}(double,double)`, args, sample);
  }
}
