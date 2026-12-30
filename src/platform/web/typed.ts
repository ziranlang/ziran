import { ZX01, ZX01_TYPE } from "../../zx/opcodes.ts";

// Typed registers keep the native runtime's representation: an i32 is its
// unsigned word as a Number, f32 and f64 are Numbers, a bool is a boolean and
// an i64 is its unsigned bit pattern as a BigInt.
export type Typed = number | bigint | boolean;

const MIN64 = -(1n << 63n);

function i64(op: number, x: bigint, y: bigint): bigint {
  switch (op) {
    case ZX01.ADD:
      return BigInt.asUintN(64, x + y);
    case ZX01.SUB:
      return BigInt.asUintN(64, x - y);
    case ZX01.MUL:
      return BigInt.asUintN(64, x * y);
    case ZX01.NEG:
      return BigInt.asUintN(64, -x);
    case ZX01.SDIV:
    case ZX01.SREM: {
      if (!y) {
        throw Error("i64 division by zero");
      }
      const a = BigInt.asIntN(64, x),
        b = BigInt.asIntN(64, y);
      if (a === MIN64 && b === -1n) {
        return op === ZX01.SDIV ? x : 0n;
      }
      return BigInt.asUintN(64, op === ZX01.SDIV ? a / b : a % b);
    }
    case ZX01.UDIV:
    case ZX01.UREM:
      if (!y) {
        throw Error("i64 division by zero");
      }
      return op === ZX01.UDIV ? x / y : x % y;
    case ZX01.BAND:
      return x & y;
    case ZX01.BOR:
      return x | y;
    case ZX01.XOR:
      return x ^ y;
    case ZX01.SHL:
      return BigInt.asUintN(64, x << (y & 63n));
    case ZX01.LSHR:
      return x >> (y & 63n);
    case ZX01.ASHR:
      return BigInt.asUintN(64, BigInt.asIntN(64, x) >> (y & 63n));
    default:
      throw Error("invalid i64 operation");
  }
}

// Rounding each single-precision operand result through binary64 is exact
// for addition, subtraction, multiplication and division of binary32 values.
function float(type: number, op: number, x: number, y: number): number {
  const round = type === ZX01_TYPE.F32 ? Math.fround : (v: number) => v;
  switch (op) {
    case ZX01.ADD:
      return round(x + y);
    case ZX01.SUB:
      return round(x - y);
    case ZX01.MUL:
      return round(x * y);
    case ZX01.DIV:
      return round(x / y);
    case ZX01.FREM:
      return round(x % y);
    case ZX01.NEG:
      return -x;
    case ZX01.FLOOR:
      return Math.floor(x);
    case ZX01.CEIL:
      return Math.ceil(x);
    case ZX01.TRUNC:
      return Math.trunc(x);
    case ZX01.SQRT:
      return round(Math.sqrt(x));
    default:
      throw Error("invalid float operation");
  }
}

// i32 operations share the runtime's existing word implementation.
export function typedWide(type: number, op: number, x: Typed, y: Typed): Typed {
  if (type === ZX01_TYPE.I64) {
    return i64(op, x as bigint, y as bigint);
  }
  return float(type, op, x as number, y as number);
}

export function typedCompare(type: number, predicate: number, x: Typed, y: Typed) {
  if (type === ZX01_TYPE.F32 || type === ZX01_TYPE.F64) {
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
    a = type === ZX01_TYPE.I64 ? BigInt.asIntN(64, x as bigint) : (x as number) | 0;
    b = type === ZX01_TYPE.I64 ? BigInt.asIntN(64, y as bigint) : (y as number) | 0;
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
      if (from === ZX01_TYPE.I32) {
        const value = mode === 3 ? (x as number) | 0 : (x as number);
        return to === ZX01_TYPE.F32 ? Math.fround(value) : value;
      }
      const value = mode === 3 ? BigInt.asIntN(64, x as bigint) : (x as bigint);
      return to === ZX01_TYPE.F32 ? single(value) : Number(value);
    }
    case 5:
    case 6: {
      const value = Math.trunc(x as number);
      const signed = mode === 5;
      const limit = to === ZX01_TYPE.I32 ? 2 ** 32 : 2 ** 64;
      if (
        !(signed
          ? value >= -limit / 2 && value < limit / 2
          : value >= 0 && value < limit)
      ) {
        throw Error("out of range integer conversion");
      }
      return to === ZX01_TYPE.I32 ? value >>> 0 : BigInt.asUintN(64, BigInt(value));
    }
    case 7:
      return x;
    case 8:
      return Math.fround(x as number);
    case 9:
      if (from === ZX01_TYPE.I32) {
        scratch.setUint32(0, x as number);
        return scratch.getFloat32(0);
      }
      if (from === ZX01_TYPE.F32) {
        scratch.setFloat32(0, x as number);
        return scratch.getUint32(0);
      }
      if (from === ZX01_TYPE.I64) {
        scratch.setBigUint64(0, x as bigint);
        return scratch.getFloat64(0);
      }
      scratch.setFloat64(0, x as number);
      return scratch.getBigUint64(0);
    case 10:
      return (x as number) >>> 0;
    default:
      throw Error("invalid conversion");
  }
}

export function typedConst(type: number, low: number, high: number): Typed {
  switch (type) {
    case ZX01_TYPE.BOOL:
      return low !== 0;
    case ZX01_TYPE.I32:
      return low >>> 0;
    case ZX01_TYPE.I64:
      return (BigInt(high >>> 0) << 32n) | BigInt(low >>> 0);
    case ZX01_TYPE.F32:
      scratch.setUint32(0, low >>> 0);
      return scratch.getFloat32(0);
    default:
      scratch.setUint32(0, high >>> 0);
      scratch.setUint32(4, low >>> 0);
      return scratch.getFloat64(0);
  }
}

export function typedUnbox(type: number, value: unknown): Typed {
  if (
    type === ZX01_TYPE.BOOL ? typeof value !== "boolean" : typeof value !== "number"
  ) {
    throw Error("unbox type mismatch");
  }
  return value as Typed;
}

export function typedArgument(type: number, value: unknown): Typed {
  if (type === ZX01_TYPE.I64 ? typeof value !== "bigint" : typeof value !== "number") {
    throw Error("invalid typed argument");
  }
  return type === ZX01_TYPE.F32 ? Math.fround(value as number) : (value as Typed);
}

// ---------- linear C memory ----------

const RESERVED = 16;
const STACK = 1 << 20;
const MARK = 0x9e3779b9;

// Mirrors ZX_LOAD_*, ZX_STORE_* and ZX_MEMORY_* in src/zx/ops01.h.
const Load = {
  U8: 0,
  S8: 1,
  U16: 2,
  S16: 3,
  I32: 4,
  I64: 5,
  F32: 6,
  F64: 7,
  Pointer: 8,
  Value: 9
} as const;

const Store = {
  I8: 0,
  I16: 1,
  I32: 2,
  I64: 3,
  F32: 4,
  F64: 5,
  Pointer: 6,
  Value: 7
} as const;

export const Memory = {
  Alloc: 0,
  Free: 1,
  Resize: 2,
  Copy: 3,
  Fill: 4,
  Compare: 5,
  Zeroed: 6,
  Text: 7,
  Enter: 8,
  Leave: 9,
  Length: 10,
  Data: 11,
  Utf8: 12,
  TextBytes: 13,
  Array: 14,
  Bytes: 15,
  Units: 16,
  UnitData: 17,
  TreeData: 18,
  Tree: 19,
  Trim: 20
} as const;

function sizeClass(bytes: number) {
  let c = 4;
  while (c < 31 && 2 ** c < bytes) {
    c++;
  }
  return c;
}

const SHORT_TEXT = 48;
const PAGE = 10;
const textEncoder = new TextEncoder();
const textDecoder = new TextDecoder();
const markDecoder = new TextDecoder("utf-8", { ignoreBOM: true });

// A trap ends the program. The runtime that raised it runs no guest code again,
// so no guest handler or cleanup can observe it.
export class ZxTrap extends Error {
  constructor(reason: string) {
    super(`trap: ${reason}`);
    this.name = "ZxTrap";
  }
}

const loadWidths = [1, 1, 2, 2, 4, 8, 4, 8, 4, 4];
const storeWidths = [1, 2, 4, 8, 4, 8, 8, 4];

// One linear byte array per runtime, as in the native runtime: power-of-two
// size classes behind eight-byte headers, a shadow stack, and dynamic values
// held in a table keyed by address and validated by a marker word.
export class LinearMemory {
  bytes = new Uint8Array(0);
  view = new DataView(this.bytes.buffer);
  top = RESERVED;
  stack = 0;
  stackLimit = 0;
  bins = new Uint32Array(32);
  refs = new Map<number, unknown>();
  // How many of them each page of memory holds. Nearly all copied or freed bytes
  // hold none, and then nobody has to go through the table.
  private refPages = new Map<number, number>();
  trap: (reason: string) => never;

  constructor(trap: (reason: string) => never) {
    this.trap = trap;
  }

  // Every access lies inside the memory's current size.
  check(address: number, bytes: number) {
    if (address + bytes > this.bytes.length) {
      this.trap("memory access out of range");
    }
  }

  // Report failure to the caller, which returns the null address.
  grow(needed: number) {
    let size = this.bytes.length || 65536;
    while (size < needed) {
      size *= 2;
    }
    if (size > 0xfffff000) {
      return false;
    }
    let bytes: Uint8Array<ArrayBuffer>;
    try {
      bytes = new Uint8Array(size);
    } catch {
      return false;
    }
    bytes.set(this.bytes);
    this.bytes = bytes;
    this.view = new DataView(bytes.buffer);
    return true;
  }

  alloc(bytes: number) {
    if (bytes > 2 ** 31) {
      return 0;
    }
    const c = sizeClass(bytes || 1);
    let address = this.bins[c];
    if (address) {
      this.bins[c] = this.view.getUint32(address - 4, true);
    } else {
      const end = this.top + 8 + 2 ** c;
      if (end > this.bytes.length && !this.grow(end)) {
        return 0;
      }
      address = this.top + 8;
      this.top = end;
    }
    this.view.setUint32(address - 8, c, true);
    // The live byte length becomes the next free address on release.
    this.view.setUint32(address - 4, bytes, true);
    return address;
  }

  capacity(address: number) {
    this.check(address - 8, 8);
    return 2 ** (this.view.getUint32(address - 8, true) & 31);
  }

  free(address: number) {
    if (!address) {
      return;
    }
    const capacity = this.capacity(address);
    const c = 31 - Math.clz32(capacity);
    this.check(address, capacity);
    this.dropRefs(address, address + capacity);
    this.view.setUint32(address - 4, this.bins[c], true);
    this.bins[c] = address;
  }

  resize(address: number, bytes: number) {
    if (!address) {
      return this.alloc(bytes);
    }
    const capacity = this.capacity(address);
    if (bytes <= capacity) {
      this.view.setUint32(address - 4, bytes, true);
      return address;
    }
    const next = this.alloc(bytes);
    if (next) {
      this.copy(next, address, capacity);
      this.free(address);
    }
    return next;
  }

  zeroed(count: number, size: number) {
    const bytes = count * size;
    if (bytes > 2 ** 31) {
      return 0;
    }
    const address = this.alloc(bytes);
    if (address) {
      this.bytes.fill(0, address, address + bytes);
    }
    return address;
  }

  enter(bytes: number) {
    if (!this.stackLimit) {
      this.stackLimit = this.alloc(STACK);
      if (!this.stackLimit) {
        throw Error("out of memory");
      }
      this.stack = this.stackLimit + STACK;
    }
    const frame = (bytes + 15) & ~15;
    if (this.stack - frame < this.stackLimit) {
      throw new RangeError("stack overflow (C frames exceed the shadow stack)");
    }
    this.stack -= frame;
    this.bytes.fill(0, this.stack, this.stack + bytes);
    return this.stack;
  }

  leave(bytes: number) {
    this.stack += (bytes + 15) & ~15;
  }

  // After an exception, return to the pointer saved on entry. Zero was
  // saved before the stack existed and means its top.
  restore(saved: number) {
    this.stack = saved || !this.stackLimit ? saved : this.stackLimit + STACK;
  }

  // The addresses from FIRST up to END that hold a dynamic value.
  private refsIn(first: number, end: number): number[] {
    const found: number[] = [];
    if (end <= first) {
      return found;
    }
    let held = false;
    for (let page = first >>> PAGE; page <= (end - 1) >>> PAGE && !held; page++) {
      held = this.refPages.has(page);
    }
    if (!held) {
      return found;
    }
    if (end - first < this.refs.size) {
      for (let address = first; address < end; address++) {
        if (this.refs.has(address)) {
          found.push(address);
        }
      }
      return found;
    }
    for (const address of this.refs.keys()) {
      if (address >= first && address < end) {
        found.push(address);
      }
    }
    return found;
  }

  dropRefs(first: number, end: number) {
    for (const address of this.refsIn(first, end)) {
      this.refs.delete(address);
      const page = address >>> PAGE,
        left = this.refPages.get(page)! - 1;
      if (left) {
        this.refPages.set(page, left);
      } else {
        this.refPages.delete(page);
      }
    }
  }

  storeValue(address: number, value: unknown) {
    if (!this.refs.has(address)) {
      const page = address >>> PAGE;
      this.refPages.set(page, (this.refPages.get(page) ?? 0) + 1);
    }
    this.refs.set(address, value);
    this.view.setUint32(address, (address ^ MARK) >>> 0, true);
  }

  // Memory never given a dynamic value reads as the Number 0, the C null.
  loadValue(address: number) {
    return this.refs.has(address) &&
      this.view.getUint32(address, true) === (address ^ MARK) >>> 0
      ? this.refs.get(address)
      : 0;
  }

  copy(to: number, from: number, bytes: number) {
    if (!bytes) {
      return;
    }
    this.check(from, bytes);
    this.check(to, bytes);
    const moved: [number, unknown][] = [];
    for (const address of this.refsIn(from, from + bytes)) {
      if (this.view.getUint32(address, true) === (address ^ MARK) >>> 0) {
        moved.push([to + address - from, this.refs.get(address)]);
      }
    }
    this.bytes.copyWithin(to, from, from + bytes);
    for (const [address, value] of moved) {
      this.storeValue(address, value);
    }
  }

  load(kind: number, address: number): unknown {
    this.check(address, loadWidths[kind]);
    const view = this.view;
    switch (kind) {
      case Load.U8:
        return this.bytes[address];
      case Load.S8:
        return view.getInt8(address) >>> 0;
      case Load.U16:
        return view.getUint16(address, true);
      case Load.S16:
        return view.getInt16(address, true) >>> 0;
      case Load.I32:
      case Load.Pointer:
        return view.getUint32(address, true);
      case Load.I64:
        return view.getBigUint64(address, true);
      case Load.F32:
        return view.getFloat32(address, true);
      case Load.F64:
        return view.getFloat64(address, true);
      default:
        return this.loadValue(address);
    }
  }

  store(kind: number, address: number, value: unknown) {
    this.check(address, storeWidths[kind]);
    const view = this.view;
    switch (kind) {
      case Store.I8:
        this.bytes[address] = value as number;
        return;
      case Store.I16:
        view.setUint16(address, value as number, true);
        return;
      case Store.I32:
        view.setUint32(address, value as number, true);
        return;
      case Store.Pointer:
        view.setBigUint64(address, BigInt(value as number), true);
        return;
      case Store.I64:
        view.setBigUint64(address, value as bigint, true);
        return;
      case Store.F32:
        view.setFloat32(address, value as number, true);
        return;
      case Store.F64:
        view.setFloat64(address, value as number, true);
        return;
      default:
        this.storeValue(address, value);
    }
  }

  // Most texts are a name or a word. The host's decoder costs far more to call
  // than such a text costs to read.
  private text(at: number, length: number, decoder: typeof textDecoder): string {
    if (length <= SHORT_TEXT) {
      let text = "";
      for (let i = at; i < at + length; i++) {
        const byte = this.bytes[i];
        if (byte > 127) {
          return decoder.decode(this.bytes.subarray(at, at + length));
        }
        text += String.fromCharCode(byte);
      }
      return text;
    }
    return decoder.decode(this.bytes.subarray(at, at + length));
  }

  textAt(at: number, length: number) {
    return this.text(at, length, markDecoder);
  }

  // a, b and c are i32 except a text value for Utf8, a byte string for Data
  // and a string for UnitData.
  operation(op: number, a: unknown, b: unknown, c: unknown): unknown {
    const x = a as number,
      y = b as number,
      z = c as number;
    switch (op) {
      case Memory.Alloc:
        return this.alloc(x);
      case Memory.Trim:
        // ArrayBuffer cannot release individual pages.
        return 0;
      case Memory.Free:
        this.free(x);
        return undefined;
      case Memory.Resize:
        return this.resize(x, y);
      case Memory.Copy:
        this.copy(x, y, z);
        return undefined;
      case Memory.Fill:
        if (z) {
          this.check(x, z);
        }
        this.bytes.fill(y & 255, x, x + z);
        return undefined;
      case Memory.Compare: {
        if (z) {
          this.check(x, z);
          this.check(y, z);
        }
        for (let i = 0; i < z; i++) {
          const left = this.bytes[x + i],
            right = this.bytes[y + i];
          if (left !== right) {
            return left < right ? 0xffffffff : 1;
          }
        }
        return 0;
      }
      case Memory.Zeroed:
        return this.zeroed(x, y);
      case Memory.Text:
        return this.text(x, this.length(x), textDecoder);
      case Memory.Enter:
        return this.enter(x);
      case Memory.Leave:
        this.leave(x);
        return undefined;
      case Memory.Length:
        return this.length(x);
      case Memory.Data: {
        if (typeof b !== "string") {
          throw Error("data requires a string");
        }
        const text = b;
        if (text.length) {
          this.check(x, text.length);
        }
        for (let i = 0; i < text.length; i++) {
          this.bytes[x + i] = text.charCodeAt(i);
        }
        return undefined;
      }
      case Memory.Utf8: {
        const text = a as string;
        if (text.length <= SHORT_TEXT) {
          const start = this.alloc(text.length + 1);
          if (!start) {
            return 0;
          }
          let at = 0;
          for (; at < text.length; at++) {
            const unit = text.charCodeAt(at);
            if (unit > 127) {
              break;
            }
            this.bytes[start + at] = unit;
          }
          if (at === text.length) {
            this.bytes[start + at] = 0;
            return start;
          }
          this.free(start);
        }
        const encoded = textEncoder.encode(text);
        const address = this.alloc(encoded.length + 1);
        if (!address) {
          return 0;
        }
        this.bytes.set(encoded, address);
        this.bytes[address + encoded.length] = 0;
        return address;
      }
      case Memory.Array: {
        if (y) {
          this.check(x, 4 * y);
        }
        const values = new Array(y);
        for (let i = 0; i < y; i++) {
          values[i] = this.loadValue(x + 4 * i);
        }
        return values;
      }
      case Memory.TextBytes: {
        if (y) {
          this.check(x, y);
        }
        return this.text(x, y, markDecoder);
      }
      case Memory.Units: {
        if (y) {
          this.check(x, 2 * y);
        }
        let text = "";
        for (let i = 0; i < y; i += 8192) {
          const units = new Array(Math.min(8192, y - i));
          for (let j = 0; j < units.length; j++) {
            const at = x + 2 * (i + j);
            units[j] = this.bytes[at] | (this.bytes[at + 1] << 8);
          }
          text += String.fromCharCode(...units);
        }
        return text;
      }
      case Memory.UnitData: {
        if (typeof b !== "string") {
          throw Error("unit data requires a string");
        }
        const count = Math.min(b.length, z);
        if (count) {
          this.check(x, 2 * count);
        }
        for (let i = 0; i < count; i++) {
          const unit = b.charCodeAt(i);
          this.bytes[x + 2 * i] = unit & 255;
          this.bytes[x + 2 * i + 1] = unit >>> 8;
        }
        return b.length;
      }
      default:
        throw Error("invalid memory operation");
    }
  }

  length(address: number) {
    this.check(address, 1);
    const near = address + SHORT_TEXT;
    let end = address;
    while (this.bytes[end]) {
      if (++end === near) {
        end = this.bytes.indexOf(0, end);
        break;
      }
    }
    if (end < 0 || end >= this.bytes.length) {
      this.trap("memory access out of range");
    }
    return end - address;
  }
}
