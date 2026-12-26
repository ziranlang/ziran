import type { Case } from "./cases.ts";

export const bigNumbers: Case[] = [];
const integer = "java.math.BigInteger",
  decimal = "java.math.BigDecimal";
for (const owner of [integer, decimal]) {
  const whole = owner === integer;
  const name = whole ? "BigInteger" : "BigDecimal";
  const init = `new ${owner}("${whole ? "-123456789012345678901234567891" : "-12345678901234567890.012300"}")`;
  function add(sig: string, expression: string, setup = `var a=${init};`) {
    const api = owner + "." + sig;
    bigNumbers.push({
      api,
      id: "big-number-" + api,
      section: "",
      batch: true,
      setup,
      expression
    });
  }
  function text(sig: string, expression: string, setup?: string) {
    add(sig, expression + ".toString()", setup);
  }
  for (const constant of ["ZERO", "ONE", "TWO", "TEN"]) {
    text(constant, owner + "." + constant, "");
  }
  text(name + "(java.lang.String)", init, "");
  text("valueOf(long)", owner + ".valueOf(-321)", "");
  for (const f of ["abs", "negate"]) {
    text(f + "()", `a.${f}()`);
  }
  for (const f of ["signum", "hashCode", "intValue", "toString"]) {
    add(f + "()", `a.${f}()`);
  }
  for (const f of [
    "longValue",
    "byteValueExact",
    "shortValueExact",
    "intValueExact",
    "longValueExact"
  ]) {
    add(f + "()", `a.${f}()`, `var a=new ${owner}("${whole ? "-87" : "-87.00"}");`);
  }
  for (const f of ["doubleValue", "floatValue"]) {
    add(
      f + "()",
      `a.${f}()==${whole ? "-87.0" : "-87.25"}`,
      `var a=new ${owner}("${whole ? "-87" : "-87.25"}");`
    );
  }
  const pair = `var a=${init};var b=new ${owner}("${whole ? "98765432109" : "2.50"}");`;
  for (const f of [
    "add",
    "subtract",
    "multiply",
    "divide",
    "remainder",
    "min",
    "max",
    ...(whole
      ? ["and", "or", "xor", "andNot", "gcd", "mod", "parallelMultiply"]
      : ["divideToIntegralValue"])
  ]) {
    text(`${f}(${owner})`, `a.${f}(b)`, pair);
  }
  add(`compareTo(${owner})`, "a.compareTo(b)", pair);
  add(
    "equals(java.lang.Object)",
    whole ? `a.equals(${init})` : "a.equals(a.stripTrailingZeros())"
  );
  add(
    `divideAndRemainder(${owner})`,
    'q[0].toString()+","+q[1].toString()',
    pair + "var q=a.divideAndRemainder(b);"
  );
  text("pow(int)", "a.pow(3)");
  if (whole) {
    text(
      "BigInteger(java.lang.String,int)",
      `new ${integer}("-abcdeffff123456789abc",16)`,
      ""
    );
    for (const f of ["bitLength", "bitCount", "getLowestSetBit"]) {
      add(f + "()", `a.${f}()`);
    }
    for (const f of ["clearBit", "flipBit", "setBit", "shiftLeft", "shiftRight"]) {
      text(f + "(int)", `a.${f}(79)`);
    }
    text("not()", "a.not()");
    add("testBit(int)", "a.testBit(80)");
    add("toString(int)", "a.toString(36)");
    text("sqrt()", "a.abs().sqrt()");
    add(
      "sqrtAndRemainder()",
      'q[0].toString()+","+q[1].toString()',
      `var q=${init}.abs().sqrtAndRemainder();`
    );
    text(`modPow(${integer},${integer})`, `a.modPow(${integer}.valueOf(37),b)`, pair);
    text(`modInverse(${integer})`, `a.modInverse(${integer}.valueOf(101))`);
  } else {
    for (const kind of ["int", "long"]) {
      text(
        `BigDecimal(${kind})`,
        `new ${decimal}(input)`,
        kind === "long"
          ? "var input=java.math.BigInteger.valueOf(-123).longValue();"
          : "int input=-123;"
      );
    }
    for (const scale of [false, true]) {
      text(
        `BigDecimal(${integer}${scale ? ",int" : ""})`,
        `new ${decimal}(new ${integer}("123456789012345678901")${scale ? ",5" : ""})`,
        ""
      );
    }
    text("valueOf(long,int)", `${decimal}.valueOf(123,-3)`, "");
    text("valueOf(double)", `${decimal}.valueOf(12.375)`, "");
    for (const f of ["scale", "precision", "toPlainString", "toEngineeringString"]) {
      add(
        f + "()",
        `a.${f}()`,
        f === "toEngineeringString" ? `var a=new ${decimal}("1.2345E-12");` : undefined
      );
    }
    for (const f of [
      "plus",
      "stripTrailingZeros",
      "ulp",
      "unscaledValue",
      "toBigInteger"
    ]) {
      text(f + "()", `a.${f}()`);
    }
    text(
      "toBigIntegerExact()",
      `a.toBigIntegerExact()`,
      `var a=new ${decimal}("-234.000");`
    );
    for (const f of [
      "movePointLeft",
      "movePointRight",
      "scaleByPowerOfTen",
      "setScale"
    ]) {
      text(f + "(int)", `a.${f}(9)`);
    }
    text("setScale(int,int)", "a.setScale(3,4)");
    text(
      "setScale(int,java.math.RoundingMode)",
      "a.setScale(3,java.math.RoundingMode.FLOOR)"
    );
  }
}
for (const [types, args] of [
  ["int", "4"],
  ["java.math.RoundingMode", "java.math.RoundingMode.CEILING"],
  ["int,int", "3,6"],
  ["int,java.math.RoundingMode", "2,java.math.RoundingMode.HALF_EVEN"]
]) {
  const api = `${decimal}.divide(${decimal},${types})`;
  bigNumbers.push({
    api,
    id: "big-number-" + api,
    section: "",
    batch: true,
    setup: `var a=new ${decimal}("-22.0");var b=new ${decimal}("7");`,
    expression: `a.divide(b,${args}).toString()`
  });
}
for (const [owner, sig, args] of [
  [integer, "byte[]", "new byte[]{-1,2,3}"],
  [integer, "byte[],int,int", "new byte[]{1,-127,3,4},1,2"],
  [integer, "int,byte[]", "-1,new byte[]{-1,2,3}"],
  [integer, "int,byte[],int,int", "1,new byte[]{1,-127,3,4},1,2"],
  [decimal, "char[]", "new char[]{'-','2','.','3','0'}"],
  [decimal, "char[],int,int", "new char[]{'a','2','.','3','0','b'},1,4"],
  [decimal, "double", "0.1"]
]) {
  const api = `${owner}.${owner.substring(10)}(${sig})`;
  bigNumbers.push({
    api,
    id: "big-number-" + api,
    section: "",
    batch: true,
    expression: `new ${owner}(${args}).toString()`
  });
}
const bytesApi = integer + ".toByteArray()";
bigNumbers.push({
  api: bytesApi,
  id: "big-number-" + bytesApi,
  section: "",
  batch: true,
  setup: `var x=new ${integer}("-123456789012345678901234567891");`,
  expression: `new ${integer}(x.toByteArray()).toString()`
});
const context = "java.math.MathContext",
  rounding = "java.math.RoundingMode";

function check(api: string, expression: string, setup = "") {
  bigNumbers.push({
    api,
    id: "big-number-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

for (const key of ["DECIMAL32", "DECIMAL64", "DECIMAL128", "UNLIMITED"]) {
  check(context + "." + key, `${context}.${key}.toString()`);
}
for (const [sig, args] of [
  ["int", "5"],
  ["int," + rounding, `5,${rounding}.CEILING`],
  ["java.lang.String", '"precision=7 roundingMode=HALF_DOWN"']
]) {
  check(`${context}.MathContext(${sig})`, `new ${context}(${args}).toString()`);
}
for (const [sig, expr] of [
  ["getPrecision()", "getPrecision()"],
  ["getRoundingMode()", "getRoundingMode().name()"],
  ["toString()", "toString()"],
  ["equals(java.lang.Object)", `equals(new ${context}(7,${rounding}.HALF_EVEN))`]
]) {
  check(`${context}.${sig}`, `${context}.DECIMAL32.${expr}`);
}
const mc = `new ${context}(4,${rounding}.HALF_EVEN)`;
for (const [sig, args] of [
  ["double", "0.1"],
  ["int", "98765"],
  ["long", `${integer}.valueOf(-123456).longValue()`],
  ["java.lang.String", '"999.95"'],
  [integer, `${integer}.valueOf(123456)`],
  [integer + ",int", `${integer}.valueOf(123456),3`],
  ["char[]", "new char[]{'2','.','3','4','5','6'}"],
  ["char[],int,int", "new char[]{'x','2','.','3','4','5','6'},1,6"]
]) {
  check(
    `${decimal}.BigDecimal(${sig},${context})`,
    `new ${decimal}(${args},${mc}).toString()`
  );
}
const operands = `var a=new ${decimal}("-123.45678");var b=new ${decimal}("7.5");var c=${mc};`;
for (const f of ["plus", "negate", "abs", "round"]) {
  check(`${decimal}.${f}(${context})`, `a.${f}(c).toString()`, operands);
}
for (const f of [
  "add",
  "subtract",
  "multiply",
  "divide",
  "divideToIntegralValue",
  "remainder"
]) {
  check(`${decimal}.${f}(${decimal},${context})`, `a.${f}(b,c).toString()`, operands);
}
check(
  `${decimal}.divideAndRemainder(${decimal},${context})`,
  'q[0].toString()+","+q[1].toString()',
  operands + "var q=a.divideAndRemainder(b,c);"
);
check(`${decimal}.pow(int,${context})`, "a.pow(3,c).toString()", operands);
check(rounding + ".valueOf(int)", rounding + ".valueOf(6).name()");
check(
  `${decimal}.sqrt(${context})`,
  `new ${decimal}("2").sqrt(${context}.DECIMAL128).toString()+","+new ${decimal}("1.5625").sqrt(new ${context}(2,${rounding}.HALF_EVEN)).toString()+","+new ${decimal}("4.0000").sqrt(${context}.UNLIMITED).toString()`
);
