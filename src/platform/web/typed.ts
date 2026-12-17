import { V3, V3_TYPE } from "../../zx/opcodes.ts";

// Typed registers keep the native runtime's representation: an i32 is its
// unsigned word as a Number, f32 and f64 are Numbers, a bool is a boolean and
// an i64 is its unsigned bit pattern as a BigInt.
export type Typed = number | bigint | boolean;

const MIN64 = -(1n << 63n);

function i64(op: number, x: bigint, y: bigint): bigint {
  switch (op) {
    case V3.ADD:
      return BigInt.asUintN(64, x + y);
    case V3.SUB:
      return BigInt.asUintN(64, x - y);
    case V3.MUL:
      return BigInt.asUintN(64, x * y);
    case V3.NEG:
      return BigInt.asUintN(64, -x);
    case V3.SDIV:
    case V3.SREM: {
      if (!y) {
        throw Error("i64 division by zero");
      }
      const a = BigInt.asIntN(64, x),
        b = BigInt.asIntN(64, y);
      if (a === MIN64 && b === -1n) {
        return op === V3.SDIV ? x : 0n;
      }
      return BigInt.asUintN(64, op === V3.SDIV ? a / b : a % b);
    }
    case V3.UDIV:
    case V3.UREM:
      if (!y) {
        throw Error("i64 division by zero");
      }
      return op === V3.UDIV ? x / y : x % y;
    case V3.BAND:
      return x & y;
    case V3.BOR:
      return x | y;
    case V3.XOR:
      return x ^ y;
    case V3.SHL:
      return BigInt.asUintN(64, x << (y & 63n));
    case V3.LSHR:
      return x >> (y & 63n);
    case V3.ASHR:
      return BigInt.asUintN(64, BigInt.asIntN(64, x) >> (y & 63n));
    default:
      throw Error("invalid i64 operation");
  }
}

// Rounding each single-precision operand result through binary64 is exact
// for addition, subtraction, multiplication and division of binary32 values.
function float(type: number, op: number, x: number, y: number): number {
  const round = type === V3_TYPE.F32 ? Math.fround : (v: number) => v;
  switch (op) {
    case V3.ADD:
      return round(x + y);
    case V3.SUB:
      return round(x - y);
    case V3.MUL:
      return round(x * y);
    case V3.DIV:
      return round(x / y);
    case V3.FREM:
      return round(x % y);
    case V3.NEG:
      return -x;
    default:
      throw Error("invalid float operation");
  }
}

// i32 operations share the runtime's existing word implementation.
export function typedWide(type: number, op: number, x: Typed, y: Typed): Typed {
  if (type === V3_TYPE.I64) {
    return i64(op, x as bigint, y as bigint);
  }
  return float(type, op, x as number, y as number);
}

export function typedCompare(type: number, predicate: number, x: Typed, y: Typed) {
  if (type === V3_TYPE.F32 || type === V3_TYPE.F64) {
    switch (predicate) {
      case 0:
        return x === y;
      case 1:
        return x !== y;
      case 10:
        return x < y;
      case 11:
        return x <= y;
      case 12:
        return x > y;
      case 13:
        return x >= y;
    }
    throw Error("invalid float predicate");
  }
  let a = x,
    b = y;
  if (predicate >= 2 && predicate <= 5) {
    a = type === V3_TYPE.I64 ? BigInt.asIntN(64, x as bigint) : (x as number) | 0;
    b = type === V3_TYPE.I64 ? BigInt.asIntN(64, y as bigint) : (y as number) | 0;
  }
  switch (predicate) {
    case 0:
      return a === b;
    case 1:
      return a !== b;
    case 2:
    case 6:
      return a < b;
    case 3:
    case 7:
      return a <= b;
    case 4:
    case 8:
      return a > b;
    case 5:
    case 9:
      return a >= b;
  }
  throw Error("invalid integer predicate");
}

// Round a 64-bit integer to binary32 once, ties to even, as C does.
function single(value: bigint): number {
  const negative = value < 0n;
  const magnitude = negative ? -value : value;
  if (magnitude < 1n << 53n) {
    return Math.fround(Number(value));
  }
  const shift = BigInt(magnitude.toString(2).length - 24);
  let kept = magnitude >> shift;
  const rest = magnitude - (kept << shift),
    half = 1n << (shift - 1n);
  if (rest > half || (rest === half && kept & 1n)) {
    kept += 1n;
  }
  const result = Number(kept) * 2 ** Number(shift);
  return negative ? -result : result;
}

const scratch = new DataView(new ArrayBuffer(8));

export function typedConvert(mode: number, from: number, to: number, x: Typed): Typed {
  switch (mode) {
    case 0:
      return Number((x as bigint) & 0xffffffffn);
    case 1:
      return BigInt.asUintN(64, BigInt((x as number) | 0));
    case 2:
      return BigInt(x as number);
    case 3:
    case 4: {
      if (from === V3_TYPE.I32) {
        const value = mode === 3 ? (x as number) | 0 : (x as number);
        return to === V3_TYPE.F32 ? Math.fround(value) : value;
      }
      const value = mode === 3 ? BigInt.asIntN(64, x as bigint) : (x as bigint);
      return to === V3_TYPE.F32 ? single(value) : Number(value);
    }
    case 5:
    case 6: {
      const value = Math.trunc(x as number);
      const signed = mode === 5;
      const limit = to === V3_TYPE.I32 ? 2 ** 32 : 2 ** 64;
      if (
        !(signed
          ? value >= -limit / 2 && value < limit / 2
          : value >= 0 && value < limit)
      ) {
        throw Error("out of range integer conversion");
      }
      return to === V3_TYPE.I32 ? value >>> 0 : BigInt.asUintN(64, BigInt(value));
    }
    case 7:
      return x;
    case 8:
      return Math.fround(x as number);
    case 9:
      if (from === V3_TYPE.I32) {
        scratch.setUint32(0, x as number);
        return scratch.getFloat32(0);
      }
      if (from === V3_TYPE.F32) {
        scratch.setFloat32(0, x as number);
        return scratch.getUint32(0);
      }
      if (from === V3_TYPE.I64) {
        scratch.setBigUint64(0, x as bigint);
        return scratch.getFloat64(0);
      }
      scratch.setFloat64(0, x as number);
      return scratch.getBigUint64(0);
    default:
      throw Error("invalid conversion");
  }
}

export function typedConst(type: number, low: number, high: number): Typed {
  switch (type) {
    case V3_TYPE.BOOL:
      return low !== 0;
    case V3_TYPE.I32:
      return low >>> 0;
    case V3_TYPE.I64:
      return (BigInt(high >>> 0) << 32n) | BigInt(low >>> 0);
    case V3_TYPE.F32:
      scratch.setUint32(0, low >>> 0);
      return scratch.getFloat32(0);
    default:
      scratch.setUint32(0, high >>> 0);
      scratch.setUint32(4, low >>> 0);
      return scratch.getFloat64(0);
  }
}

export function typedUnbox(type: number, value: unknown): Typed {
  if (type === V3_TYPE.BOOL ? typeof value !== "boolean" : typeof value !== "number") {
    throw Error("unbox type mismatch");
  }
  return value as Typed;
}

export function typedArgument(type: number, value: unknown): Typed {
  if (type === V3_TYPE.I64 ? typeof value !== "bigint" : typeof value !== "number") {
    throw Error("invalid typed argument");
  }
  return type === V3_TYPE.F32 ? Math.fround(value as number) : (value as Typed);
}
