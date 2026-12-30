// WebAssembly binary encoding for the numeric ZX compiler. Keep the surface
// small: fixed signatures, direct calls, one memory and structured branches.
import type { LinearMemory } from "./typed.ts";

export const I32 = 0x7f,
  F64 = 0x7c;
export const op = {
  unreachable: 0,
  block: 2,
  loop: 3,
  if: 4,
  end: 11,
  br: 12,
  brIf: 13,
  ret: 15,
  call: 16,
  get: 0x20,
  set: 0x21,
  tee: 0x22,
  drop: 0x1a,
  select: 0x1b,
  load: 0x28,
  loadByte: 0x2d,
  store: 0x36,
  storeByte: 0x3a,
  int: 0x41,
  double: 0x44,
  eqz: 0x45,
  eq: 0x46,
  ne: 0x47,
  lt: 0x48,
  ltu: 0x49,
  gt: 0x4a,
  gtu: 0x4b,
  le: 0x4c,
  leu: 0x4d,
  ge: 0x4e,
  geu: 0x4f,
  feq: 0x61,
  fne: 0x62,
  flt: 0x63,
  fgt: 0x64,
  fle: 0x65,
  fge: 0x66,
  add: 0x6a,
  sub: 0x6b,
  mul: 0x6c,
  divu: 0x6e,
  rem: 0x6f,
  remu: 0x70,
  and: 0x71,
  or: 0x72,
  xor: 0x73,
  shl: 0x74,
  shr: 0x75,
  shru: 0x76,
  neg: 0x9a,
  fadd: 0xa0,
  fsub: 0xa1,
  fmul: 0xa2,
  div: 0xa3,
  float: 0xb7,
  floatu: 0xb8
};

export function index(n: number) {
  const bytes: number[] = [];
  while (n >= 128) {
    bytes.push((n & 127) | 128);
    n >>>= 7;
  }
  bytes.push(n);
  return bytes;
}

export function integer(n: number) {
  const bytes = [op.int];
  n |= 0;
  while (n < -64 || n > 63) {
    bytes.push((n & 127) | 128);
    n >>= 7;
  }
  bytes.push(n & 127);
  return bytes;
}

export function double(n: number) {
  const data = new DataView(new ArrayBuffer(8));
  data.setFloat64(0, n, true);
  return [op.double, ...new Uint8Array(data.buffer)];
}

const sized = (bytes: number[]) => index(bytes.length).concat(bytes);
const vector = (entries: number[][]) => index(entries.length).concat(entries.flat());
const section = (id: number, entries: number[][]) =>
  [id].concat(sized(vector(entries)));
const name = (key: string) => sized(Array.from(new TextEncoder().encode(key)));

export interface Body {
  params: number[];
  result: number;
  locals: number[];
  code: number[];
}

const imports = [
  { name: "word", params: [F64], result: I32 },
  { name: "mod", params: [F64, F64], result: F64 },
  { name: "fail", params: [I32], result: 0 },
  { name: "load", params: [I32, I32], result: I32 },
  { name: "store", params: [I32, I32, I32], result: 0 }
];
export const word = imports.length,
  load = 3,
  store = 4,
  mod = 1,
  fail = 2;

export class WasmModule {
  bodies: Body[] = [];
  exports = new Map<number, number>();

  constructor() {
    // ToInt32 wraps, including negative input. The low 32 bits of a
    // truncated signed i64 suffice until a double reaches the i64 limit.
    this.add({
      params: [F64],
      result: I32,
      locals: [],
      code: [
        op.get,
        0,
        0x99,
        ...double(2 ** 63),
        op.flt,
        op.if,
        I32,
        op.get,
        0,
        0xfc,
        6,
        0xa7,
        5,
        op.get,
        0,
        op.call,
        0,
        op.end
      ]
    });
  }

  add(body: Body) {
    const id = imports.length + this.bodies.length;
    this.bodies.push(body);
    return id;
  }

  instantiate(pages: number, strings: string[], linear?: LinearMemory) {
    const types = [...imports, ...this.bodies].map(({ params, result }) => [
      0x60,
      ...sized(params),
      ...(result ? [1, result] : [0])
    ]);
    const functions = this.bodies.map((_, i) => index(imports.length + i));
    const bodies = this.bodies.map(({ locals, code }) => {
      const groups: number[][] = [];
      for (const type of locals) {
        const last = groups.at(-1);
        if (last && last[1] === type) {
          last[0]++;
        } else {
          groups.push([1, type]);
        }
      }
      return sized(
        vector(groups.map(([count, type]) => [...index(count), type])).concat(
          code,
          op.end
        )
      );
    });
    const bytes = [0, 97, 115, 109, 1, 0, 0, 0].concat(
      section(1, types),
      section(
        2,
        imports.map((entry, i) => [...name("zx"), ...name(entry.name), 0, ...index(i)])
      ),
      section(3, functions),
      section(5, [[0, ...index(pages)]]),
      section(7, [
        [...name("memory"), 2, 0],
        ...Array.from(this.exports, ([id, fn]) => [
          ...name(String(id)),
          0,
          ...index(fn)
        ])
      ]),
      section(10, bodies)
    );
    const module = new WebAssembly.Module(new Uint8Array(bytes));
    // Numeric kernels without memory operations can omit linear memory.
    function memory(): LinearMemory {
      if (!linear) {
        throw Error("WebAssembly memory operation without linear memory");
      }
      return linear;
    }
    return new WebAssembly.Instance(module, {
      zx: {
        // Keep guest addresses unsigned and use the same memory as the JS
        // frames, including after a growth or an exception mid-call.
        load: (kind: number, address: number) => memory().load(kind, address >>> 0),
        store: (kind: number, address: number, value: number) =>
          memory().store(kind, address >>> 0, value >>> 0),
        word: (n: number) => n | 0,
        mod: (x: number, y: number) => x % y,
        fail: (message: number) => {
          if (message < 0) {
            throw Error("numeric operator requires numbers");
          }
          throw strings[message];
        }
      }
    }).exports;
  }
}
