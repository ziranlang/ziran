import type { Case } from "./cases.ts";

export const wrappers: Case[] = [];
const str = "java.lang.String",
  seq = "java.lang.CharSequence",
  obj = "java.lang.Object";
for (const name of [
  "Integer",
  "Short",
  "Byte",
  "Long",
  "Boolean",
  "Double",
  "Float",
  "Character",
  "Number"
]) {
  const owner = "java.lang." + name,
    num = name === "Number",
    boolean = name === "Boolean",
    floating = name === "Float" || name === "Double",
    character = name === "Character",
    integer = name === "Integer" || name === "Long",
    primitive = name === "Integer" ? "int" : character ? "char" : name.toLowerCase(),
    lit = character
      ? "'q'"
      : boolean
        ? "true"
        : floating
          ? name === "Float"
            ? "2.75f"
            : "2.75"
          : name === "Short"
            ? "(short)400"
            : name === "Byte"
              ? "(byte)-18"
              : "-429";
  const input = boolean ? '"TrUe"' : floating ? '"-4.25"' : '"-42"';
  const init = num ? "Number a=new Integer(514);" : `var a=new ${name}(${lit});`;
  function add(sig: string, expr: string, setup = "") {
    const api = owner + "." + sig;
    wrappers.push({
      api,
      id: "wrapper-" + api,
      batch: true,
      setup,
      expression: expr,
      section: ""
    });
  }
  if (name === "Float") {
    add("floatToIntBits(float)", "Float.floatToIntBits(-12.5f)");
    add("floatToRawIntBits(float)", "Float.floatToRawIntBits(-0.0f)");
    add("intBitsToFloat(int)", "(int)(Float.intBitsToFloat(1069547520)*10)");
    add("float16ToFloat(short)", "(int)(Float.float16ToFloat((short)15872)*10)");
    add("floatToFloat16(float)", "Float.floatToFloat16(-2.75f)");
    add("toHexString(float)", "Float.toHexString(-12.5f)");
  }
  if (name === "Double") {
    add(
      "longBitsToDouble(long)",
      "Double.longBitsToDouble(4503599627370496L)==Double.MIN_NORMAL"
    );
    add("doubleToLongBits(double)", "Double.doubleToLongBits(Double.MIN_NORMAL)");
    add("doubleToRawLongBits(double)", "Double.doubleToRawLongBits(Double.MIN_VALUE)");
    add("toHexString(double)", "Double.toHexString(0.1)");
  }
  const call = (sig: string, args: string) =>
    add(sig, `${name}.${sig.split("(")[0]}(${args})`);
  if (!boolean && !character) {
    for (const method of ["int", "long", "short", "byte", "float", "double"]) {
      add(method + "Value()", `(int)a.${method}Value()`, init);
    }
  }
  if (num) {
    continue;
  }
  add(`${name}(${primitive})`, "a.toString()", init);
  if (!character) {
    add(`${name}(${str})`, `new ${name}(${input}).toString()`);
  }
  if (name === "Float") {
    add("Float(double)", "new Float(3.25).toString()");
  }
  add("toString()", "a.toString()", init);
  add("hashCode()", "a.hashCode()", init);
  add(`equals(${obj})`, `a.equals(new ${name}(${lit}))`, init);
  const other = boolean
    ? "false"
    : character
      ? "'a'"
      : floating
        ? "1.25" + (name === "Float" ? "f" : "")
        : name === "Byte"
          ? "(byte)10"
          : name === "Short"
            ? "(short)10"
            : "10";
  add(`compareTo(${owner})`, `a.compareTo(new ${name}(${other}))`, init);
  call(`compare(${primitive},${primitive})`, lit + "," + other);
  call(`hashCode(${primitive})`, lit);
  call(`toString(${primitive})`, lit);
  add(`valueOf(${primitive})`, `${name}.valueOf(${lit}).toString()`);
  if (!character) {
    add(`valueOf(${str})`, `${name}.valueOf(${input}).toString()`);
  }
  if (character) {
    add("charValue()", "(int)a.charValue()", init);
    call("toString(int)", "128512");
    add("reverseBytes(char)", "(int)Character.reverseBytes('Q')");
    continue;
  }
  if (boolean) {
    add("booleanValue()", "a.booleanValue()", init);
    call(`parseBoolean(${str})`, input);
    for (const op of ["logicalAnd", "logicalOr", "logicalXor"]) {
      call(op + "(boolean,boolean)", "true,false");
    }
    continue;
  }
  if (floating) {
    call(`parse${name}(${str})`, input);
    for (const method of ["isNaN", "isInfinite", "isFinite"]) {
      call(
        method + `(${primitive})`,
        `${name}.${method === "isNaN" ? "NaN" : "POSITIVE_INFINITY"}`
      );
      if (method !== "isFinite") {
        add(
          method + "()",
          `a.${method}()`,
          `var a=new ${name}(${name}.${method === "isNaN" ? "NaN" : "POSITIVE_INFINITY"});`
        );
      }
    }
    for (const m of ["max", "min", "sum"]) {
      call(
        `${m}(${primitive},${primitive})`,
        lit + "," + (name === "Float" ? "1.5f" : "1.5")
      );
    }
    continue;
  }
  const parse = "parse" + (name === "Integer" ? "Int" : name);
  call(`${parse}(${str})`, input);
  call(`${parse}(${str},int)`, '"-2a",16');
  add(`valueOf(${str},int)`, `${name}.valueOf("-2a",16).intValue()`);
  add(`decode(${str})`, `${name}.decode("-0x2a").intValue()`);
  call(`compareUnsigned(${primitive},${primitive})`, lit + "," + other);
  if (name !== "Long") {
    call(`toUnsignedLong(${primitive})`, lit);
  }
  if (!integer) {
    call(`toUnsignedInt(${primitive})`, lit);
    if (name === "Short") {
      call("reverseBytes(short)", "(short)0x1234");
    }
    continue;
  }
  const unsigned = name === "Long" ? "parseUnsignedLong" : "parseUnsignedInt";
  call(`${unsigned}(${str})`, '"42949"');
  call(`${unsigned}(${str},int)`, '"ff01",16');
  for (const m of [parse, unsigned]) {
    call(`${m}(${seq},int,int,int)`, '"x1aa7y",1,5,16');
  }
  for (const m of ["toString", "toUnsignedString"]) {
    call(`${m}(${primitive},int)`, m === "toString" ? "-1234,17" : "1234,17");
  }
  for (const m of [
    "toUnsignedString",
    "toBinaryString",
    "toOctalString",
    "toHexString",
    "signum",
    "highestOneBit",
    "lowestOneBit",
    "bitCount",
    "numberOfLeadingZeros",
    "numberOfTrailingZeros"
  ]) {
    call(`${m}(${primitive})`, m === "signum" ? "-321" : "12344");
  }
  for (const m of [
    "max",
    "min",
    "sum",
    "divideUnsigned",
    "remainderUnsigned",
    "compress",
    "expand"
  ]) {
    call(`${m}(${primitive},${primitive})`, "345,51");
  }
  for (const m of ["rotateLeft", "rotateRight"]) {
    call(`${m}(${primitive},int)`, m === "rotateLeft" ? "0x123456,3" : "0x123450,4");
  }
  for (const m of ["reverseBytes", "reverse"]) {
    call(`${m}(${primitive})`, name === "Integer" ? "0x12345678" : "0x12340000");
  }
}
