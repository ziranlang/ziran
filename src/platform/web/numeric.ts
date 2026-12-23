import { ASYNC_RESULT, OP, type ZxProgram } from "../../zx/format.ts";
import { ZX01, ZX01_TYPE } from "../../zx/opcodes.ts";
import type { LinearMemory } from "./typed.ts";
import { blocks, type Label } from "./flow.ts";
import {
  double,
  fail,
  F64,
  I32,
  index,
  integer,
  mod,
  load,
  store,
  op,
  WasmModule,
  word
} from "./wasm.ts";

// A specialization is a closed, synchronous graph. Only scalar numbers cross
// its JS boundary. C pointers inside the graph are a fixed storage identity and
// a scalar byte offset, so passing a pointer never allocates a guest object.
type Kind =
  | "i32"
  | "u32"
  | "f64"
  | "byte"
  | "bool"
  | "pointer"
  | "storage"
  | "words"
  | "function"
  | "imul"
  | "string"
  | "void";
type Projection = { max: number; bytes: number[] };
type Value = {
  kind: Kind;
  id?: number;
  constant?: number;
  local?: number;
  wide?: number;
  low?: Projection;
};
type Binding = { module: number; slot: number; value: Function | number };
type Kernel = {
  bindings: Set<Binding>;
  index: number;
  result: Kind;
  resultId?: number;
  reads: Set<number>;
  writes: Set<number>;
  depth: number;
};
type Storage = {
  module: number;
  outer: any[];
  words: Uint32Array;
  buffer: ArrayBuffer;
  offset: number;
  size: number;
  view?: Uint32Array;
};
const retry = Symbol("widen");
const unsupported = Symbol("dynamic ZX frame");

function requireStatic(condition: unknown): asserts condition {
  if (!condition) {
    throw unsupported;
  }
}

const numeric = (v: Value) => v.kind === "i32" || v.kind === "u32" || v.kind === "f64";
// Calls pass doubles by value. Reconstruct the integer projection in the
// callee only when every caller of this specialization proves the same bound.
const wordSized = (v: Value) => v.low !== undefined && v.low.max <= 0xffffffff;
const machine = (v: Value) => (v.kind === "f64" || v.kind === "pointer" ? F64 : I32);
const same = (x: Value, y: Value) =>
  x === y ||
  (x &&
    y &&
    x.kind === y.kind &&
    x.id === y.id &&
    x.local === y.local &&
    x.low?.max === y.low?.max &&
    Object.is(x.constant, y.constant));
const signed = [op.eq, op.ne, op.lt, op.le, op.gt, op.ge];
const unsigned = [op.eq, op.ne, op.ltu, op.leu, op.gtu, op.geu];
const floating = [op.feq, op.fne, op.flt, op.fle, op.fgt, op.fge];
const bitwise = [op.and, op.or, op.xor, op.shl, op.shr, op.shru];
const arithmetic = [op.fadd, op.fsub, op.fmul, op.div];
const bits = new DataView(new ArrayBuffer(8));
const typedPrototype = Object.getPrototypeOf(Uint32Array.prototype);
const typedLength = Object.getOwnPropertyDescriptor(typedPrototype, "length").get;
const typedBuffer = Object.getOwnPropertyDescriptor(typedPrototype, "buffer").get;
const copyTyped = Uint32Array.prototype.set;

function literal(lo: number, hi: number): Value {
  bits.setUint32(0, lo, true);
  bits.setUint32(4, hi, true);
  const constant = bits.getFloat64(0, true);
  return {
    kind: Object.is(constant, constant | 0)
      ? "i32"
      : Object.is(constant, constant >>> 0)
        ? "u32"
        : "f64",
    constant
  };
}

function widened(v: Value): Value {
  return v?.wide === undefined
    ? v
    : {
        kind: "f64",
        local: v.wide,
        constant: v.constant,
        low: { max: 0xffffffff, bytes: [~v.local] }
      };
}

function read(v: Value) {
  if (v.constant !== undefined) {
    return machine(v) === I32 ? integer(v.constant) : double(v.constant);
  }
  requireStatic(v.local !== undefined);
  return [~v.local];
}

function asDouble(v: Value) {
  return machine(v) === F64
    ? read(v)
    : [...read(v), v.kind === "u32" ? op.floatu : op.float];
}

function asWord(v: Value) {
  return v.low?.bytes ?? (v.kind === "f64" ? [...read(v), op.call, word] : read(v));
}
// Keep an integer projection only while the complete arithmetic expression
// remains an exactly representable integer. This permits modulo-2^32 arithmetic
// under a mask without changing the double result used by other consumers.
function projection(v: Value): Projection | undefined {
  if (machine(v) === F64) {
    return v.low;
  }
  return {
    max: v.constant === undefined ? 0xffffffff : Math.abs(v.constant),
    bytes: read(v)
  };
}

function project(kind: number, x: Value, y: Value): Projection | undefined {
  const l = projection(x),
    r = projection(y);
  if (!l || !r || kind > 2) {
    return;
  }
  const max = kind === 2 ? l.max * r.max : l.max + r.max;
  if (max > Number.MAX_SAFE_INTEGER) {
    return;
  }
  const bytes =
    kind === 2 && y.constant === 1
      ? l.bytes
      : [...l.bytes, ...r.bytes, [op.add, op.sub, op.mul][kind]];
  return { max, bytes };
}

function isFalse(v: Value) {
  requireStatic(numeric(v) || v.kind === "bool");
  if (v.kind !== "f64") {
    return [...read(v), op.eqz];
  }
  // NaN and both signs of zero are falsy.
  return [...read(v), ...double(0), op.feq, ...read(v), ...read(v), op.fne, op.or];
}

// The portable C frontend selects a numeric 0 or 1 using a branch. In Wasm
// a comparison already produces exactly this integer. Do not fold a diamond
// with another entrance or assume its conditionally initialized temp is live.
const truth = -1;

function simplify(code: number[][]) {
  const targets = new Set<number>();
  for (const [op, a, b] of code) {
    if (op === OP.JUMP) {
      targets.add(a);
    }
    if (op === OP.BRANCH) {
      targets.add(b);
    }
  }
  const result = code.slice();
  for (let pc = 0; pc + 4 < code.length; pc++) {
    const [zero, init, branch, one, set] = code.slice(pc, pc + 5);
    if (
      zero[0] !== OP.NUMBER ||
      zero[2] ||
      zero[3] ||
      init[0] !== OP.MOVE ||
      init[2] !== zero[1] ||
      branch[0] !== OP.BRANCH ||
      branch[2] !== pc + 5 ||
      one[0] !== OP.NUMBER ||
      one[2] ||
      one[3] !== 0x3ff00000 ||
      set[0] !== OP.MOVE ||
      set[1] !== init[1] ||
      set[2] !== one[1] ||
      new Set([zero[1], init[1], branch[1], one[1]]).size !== 4 ||
      [1, 2, 3, 4].some((offset) => targets.has(pc + offset))
    ) {
      continue;
    }
    result[pc + 1] = [truth, init[1], branch[1]];
    result[pc + 2] = [OP.CLEAR, one[1], 1];
    result[pc + 3] = result[pc + 4] = [OP.LINE, 0];
    pc += 4;
  }
  return result;
}

class Linker {
  wasm = new WasmModule();
  cache = new Map<string, Kernel>();
  active = new Set<number>();
  storage = new Map<number, Storage>();
  bindings = new Map<string, Binding>();
  instructions = new Map<number, number[][]>();
  bytes = 0;
  budget = 100_000;

  readonly program: ZxProgram;
  readonly globals: any[][];
  readonly functionId: (value: unknown) => number | undefined;
  readonly proxies: WeakSet<object>;
  readonly linear?: LinearMemory;
  constructor(
    program: ZxProgram,
    globals: any[][],
    functionId: (value: unknown) => number | undefined,
    proxies: WeakSet<object>,
    linear?: LinearMemory
  ) {
    this.linear = linear;
    this.program = program;
    this.globals = globals;
    this.functionId = functionId;
    this.proxies = proxies;
  }

  block(module: number) {
    let block = this.storage.get(module);
    if (!block) {
      const init = this.program.functions[this.program.modules[module]?.init];
      requireStatic(init && this.program.strings[init.name] === "__c_init");
      const outer = this.globals[module]?.[0];
      requireStatic(
        !this.proxies.has(outer) && Array.isArray(outer) && outer.length === 1
      );
      const cell = Object.getOwnPropertyDescriptor(outer, "0");
      requireStatic(cell && Object.hasOwn(cell, "value"));
      const words = cell.value;
      requireStatic(ArrayBuffer.isView(words) && words instanceof Uint32Array);
      const buffer = typedBuffer.call(words);
      const size = typedLength.call(words);
      // A copied packed block must never shadow writes to live guest memory.
      requireStatic(buffer !== this.linear?.bytes.buffer);
      requireStatic(size > 0 && this.bytes + size * 4 <= 16 * 1024 * 1024);
      requireStatic(buffer instanceof ArrayBuffer);
      for (const previous of this.storage.values()) {
        requireStatic(
          previous.words !== words && (!buffer || previous.buffer !== buffer)
        );
      }
      block = { module, outer, words, buffer, offset: this.bytes, size };
      this.bytes += size * 4;
      this.storage.set(module, block);
    }
    return block;
  }

  compile(id: number, args: Value[]): Kernel {
    const key =
      id +
      ":" +
      args.map((v) => v.kind + (v.id ?? "") + (wordSized(v) ? ":word" : "")).join(",");
    const previous = this.cache.get(key);
    if (previous) {
      return previous;
    }
    const fn = this.program.functions[id];
    requireStatic(
      fn &&
        !this.active.has(id) &&
        this.active.size < 32 &&
        !fn.captures &&
        fn.result !== ASYNC_RESULT &&
        fn.arity === args.length &&
        args.length <= 32 &&
        fn.registers <= 512 &&
        fn.code.length <= 2048
    );
    requireStatic(
      args.every((arg, i) => fn.parameters[i] === (arg.kind === "pointer" ? 5 : 1))
    );
    this.budget -= fn.code.length;
    requireStatic(this.budget >= 0);
    if (!this.instructions.has(id)) {
      requireStatic(
        fn.code.every(
          ([op, a, ...operands]) =>
            operands.length < 256 &&
            (op === OP.JUMP ||
              op === OP.LINE ||
              a < fn.registers ||
              (op === OP.CLEAR && a === fn.registers))
        )
      );
      this.instructions.set(id, simplify(fn.code));
    }
    this.active.add(id);
    // Rebuild when a join widens an integer to a double or invalidates a
    // loop-entry fact. The retry and instruction budgets bound preparation
    // independently of the guest's loop trip counts.
    try {
      const widen = new Set<number>(),
        unknown = new Set<number>(),
        varying = new Set<number>();
      for (let i = 0; i < 12; i++) {
        const frame = new Frame(this, id, args, widen, unknown, varying);
        try {
          const kernel = frame.emit();
          this.cache.set(key, kernel);
          return kernel;
        } catch (err) {
          if (err !== retry) {
            throw err;
          }
          this.budget -= fn.code.length;
          requireStatic(this.budget >= 0);
        }
      }
      throw unsupported;
    } finally {
      this.active.delete(id);
    }
  }
}

// Within one straight-line region, recognize the portable packed-word
// expressions emitted by load_integer and store_integer. The checked word
// load dominates the byte access. Discard the facts on any possible aliasing
// write, register reuse, call or control-flow join.
class PackedWords {
  ops = new Map<Value, { kind: number; left: Value; right: Value }>();
  loads = new Map<Value, { words: Value; key: Value }>();
  complements = new Map<Value, Value>();

  clear() {
    this.ops.clear();
    this.loads.clear();
    this.complements.clear();
  }
  match(value: Value, kind: number) {
    const expr = this.ops.get(value);
    return expr?.kind === kind ? expr : undefined;
  }

  // The slot and shift must address the same byte, including for a negative
  // input whose bits are reinterpreted as an unsigned C pointer offset.
  byteOffset(key: Value, shift: Value) {
    const slot = this.match(key, 17),
      scale = this.match(shift, 2);
    const lane = this.match(scale?.left, 12);
    if (
      slot?.right.constant === 2 &&
      scale?.right.constant === 8 &&
      lane?.right.constant === 3 &&
      slot.left === lane.left
    ) {
      return slot.left;
    }
  }
  load(shifted: Value) {
    const shift = this.match(shifted, 17);
    const source = this.loads.get(shift?.left);
    if (!source) {
      return;
    }
    const offset = this.byteOffset(source.key, shift.right);
    if (offset) {
      return { module: source.words.id, offset };
    }
  }
  store(words: Value, key: Value, value: Value) {
    // (raw & ~(255 << shift)) | ((v & 255) << shift), converted to u32.
    const cast = this.match(value, 17);
    if (cast?.right.constant !== 0) {
      return;
    }
    const update = this.match(cast.left, 13);
    const cleared = this.match(update?.left, 12),
      inserted = this.match(update?.right, 15);
    const mask = this.match(this.complements.get(cleared?.right), 15);
    const bits = this.match(inserted?.left, 12),
      source = this.loads.get(cleared?.left);
    if (
      !source ||
      source.words.id !== words.id ||
      source.key !== key ||
      mask?.left.constant !== 255 ||
      bits?.right.constant !== 255 ||
      mask.right !== inserted.right
    ) {
      return;
    }
    const offset = this.byteOffset(key, mask.right);
    if (offset) {
      return { offset, value: bits.left };
    }
  }
}

class Frame {
  packed = new PackedWords();
  code: number[] = [];
  joins = new Set<number>();
  locals: number[] = [];
  assignments: { start: number; end: number; local: number }[] = [];
  slots = new Map<number, number>();
  bindings = new Set<Binding>();
  reads = new Set<number>();
  writes = new Set<number>();
  depth = 1;
  result: Kind;
  resultId?: number;
  regs: Value[] = [];
  targets = new Map<number, Value[]>();
  labels: Label[] = [];
  live = true;
  pc = 0;
  readonly linker: Linker;
  readonly id: number;
  readonly args: Value[];
  readonly integerBody: boolean;
  readonly widen: Set<number>;
  readonly unknown: Set<number>;
  readonly varying: Set<number>;
  constructor(
    linker: Linker,
    id: number,
    args: Value[],
    widen: Set<number>,
    unknown: Set<number>,
    varying: Set<number>
  ) {
    this.linker = linker;
    this.id = id;
    this.args = args;
    this.integerBody = linker.program.functions[id].code.some(
      ([op]) => op === OP.I32 || op === OP.I32_ARGUMENT
    );
    this.widen = widen;
    this.unknown = unknown;
    this.varying = varying;
  }

  reg(r: number) {
    const v = this.regs[r];
    requireStatic(v);
    return v;
  }
  // One local for each physical representation of a register. A branch join
  // can discard incompatible facts without moving any live values.
  assign(r: number, type: number, bytes: number[], pure = true) {
    const key = r * 2 + Number(type === F64);
    let local = this.slots.get(key);
    if (local === undefined) {
      local = this.args.length + this.locals.length;
      this.slots.set(key, local);
      this.locals.push(type);
    }
    const start = this.code.length;
    this.code.push(...bytes, 256 + local);
    if (pure) {
      this.assignments.push({ start, end: this.code.length, local });
    }
    return local;
  }
  set(
    r: number,
    kind: Kind,
    bytes: number[],
    id?: number,
    projected?: Projection,
    pure = true
  ) {
    const local = this.assign(r, machine({ kind }), bytes, pure);
    // A register can also hold unrelated temporaries elsewhere in the frame.
    // Keep the original signedness for their reads. Only mixed joins need
    // the double, and finish() removes any unused representation.
    const wide =
      this.widen.has(r) && (kind === "i32" || kind === "u32")
        ? this.assign(r, F64, [~local, kind === "u32" ? op.floatu : op.float])
        : undefined;
    const low = projected
      ? { max: projected.max, bytes: [~this.assign(r, I32, projected.bytes)] }
      : undefined;
    this.regs[r] = { kind, local, id, low, wide };
  }
  // Negative tokens denote local.get and 256 + index denotes local.set.
  // Mark from observable operations through all branches and loop iterations.
  // The unused representation of each numeric expression disappears here.
  finish() {
    // A physical local can be reused by unrelated expressions. Within a
    // straight-line region each read depends only on its last assignment
    // (keyed by start offset). At an entry with multiple possible paths,
    // a negative key conservatively reaches all assignments of that local.
    const definitions = new Map<number, number[]>();
    const latest = new Map<number, number>();
    const roots: number[] = [];
    let cursor = 0;
    const visit = (start: number, end: number, uses: number[]) => {
      for (let pc = start; pc < end; pc++) {
        if (this.joins.has(pc)) {
          latest.clear();
        }
        const token = this.code[pc];
        if (token < 0) {
          uses.push(latest.get(~token) ?? token);
        } else if (token >= 256) {
          latest.delete(token - 256);
        }
      }
    };
    for (const { local, start, end } of this.assignments) {
      visit(cursor, start, roots);
      const deps: number[] = [];
      visit(start, end, deps);
      definitions.set(start, deps);
      latest.set(local, start);
      if (!definitions.has(~local)) {
        definitions.set(~local, []);
      }
      definitions.get(~local).push(start);
      cursor = end;
    }
    visit(cursor, this.code.length, roots);
    const needed = new Set(roots);
    for (const key of needed) {
      for (const dep of definitions.get(key) ?? []) {
        needed.add(dep);
      }
    }
    const tokens: number[] = [];
    cursor = 0;
    const append = (end: number) => {
      while (cursor < end) {
        tokens.push(this.code[cursor++]);
      }
    };
    for (const { start, end } of this.assignments) {
      if (!needed.has(start)) {
        append(start);
        cursor = end;
      }
    }
    append(this.code.length);
    // Feed adjacent consumers directly from the Wasm stack. Local indices
    // start after the parameters and only surviving locals need storage.
    const count = new Uint32Array(this.args.length + this.locals.length);
    for (const token of tokens) {
      if (token < 0) {
        count[~token]++;
      }
    }
    const locals: number[] = [],
      code: number[] = [];
    const numbers = new Map<number, number>();
    const slot = (local: number) => {
      if (local < this.args.length) {
        return local;
      }
      if (!numbers.has(local)) {
        numbers.set(local, this.args.length + locals.length);
        locals.push(this.locals[local - this.args.length]);
      }
      return numbers.get(local);
    };
    for (let i = 0; i < tokens.length; i++) {
      const token = tokens[i];
      if (token < 0) {
        code.push(op.get, ...index(slot(~token)));
      } else if (token < 256) {
        code.push(token);
      } else {
        const local = token - 256;
        if (!count[local]) {
          code.push(op.drop);
        } else if (tokens[i + 1] === ~local) {
          if (count[local] > 1) {
            code.push(op.tee, ...index(slot(local)));
          }
          i++;
        } else {
          code.push(op.set, ...index(slot(local)));
        }
      }
    }
    return { locals, code };
  }
  merge(target: number, fallthrough = false) {
    const incoming = this.targets.get(target);
    if (!incoming) {
      this.targets.set(target, this.regs.slice());
      return;
    }
    let again = false;
    for (let i = 0; i < incoming.length; i++) {
      if (incoming[i] && !same(incoming[i], this.regs[i])) {
        let x = incoming[i],
          y = this.regs[i];
        if (y && numeric(x) && numeric(y) && x.kind !== y.kind) {
          if (!this.widen.has(i)) {
            this.widen.add(i);
            again = true;
            continue;
          }
          incoming[i] = x = widened(x);
          y = widened(y);
        }
        const compatible =
          y &&
          x.kind === y.kind &&
          x.id === y.id &&
          x.local === y.local &&
          x.local !== undefined;
        // Both edges write the same physical locals. Differing constants can
        // still have exact integer projections. Use the larger magnitude and
        // drop the projection as soon as any predecessor lacks one.
        const low =
          compatible && x.low && y.low
            ? x.low.max >= y.low.max
              ? x.low
              : y.low
            : undefined;
        if (compatible && x.constant === undefined && low === x.low) {
          continue;
        }
        if (!fallthrough && target <= this.pc) {
          (compatible ? this.varying : this.unknown).add(target * 512 + i);
          again = true;
          continue;
        }
        incoming[i] = compatible
          ? { kind: x.kind, id: x.id, local: x.local, wide: x.wide, low }
          : undefined;
      }
    }
    if (again) {
      throw retry;
    }
  }
  label(label: Label) {
    if (label.kind === "endBlock" || label.kind === "endLoop") {
      this.labels.pop();
      this.code.push(op.end);
    } else {
      this.labels.push(label);
      this.code.push(label.kind === "loop" ? op.loop : op.block, 0x40);
    }
  }
  jump(target: number, condition?: Value) {
    const loop = target <= this.pc;
    let depth = this.labels.length - 1;
    while (
      depth >= 0 &&
      (this.labels[depth].pc !== target ||
        this.labels[depth].kind !== (loop ? "loop" : "block"))
    ) {
      depth--;
    }
    requireStatic(depth >= 0);
    this.merge(target);
    if (condition) {
      this.code.push(...isFalse(condition));
    }
    this.code.push(
      condition ? op.brIf : op.br,
      ...index(this.labels.length - 1 - depth)
    );
    this.live = !!condition;
  }
  binary(r: number, kind: number, x: Value, y: Value) {
    requireStatic(numeric(x) && numeric(y));
    if (kind === 12 && y.constant === 255) {
      const byte = this.packed.load(x);
      if (byte) {
        const block = this.linker.block(byte.module);
        this.set(r, "i32", [
          ...asWord(byte.offset),
          op.loadByte,
          0,
          ...index(block.offset)
        ]);
        return;
      }
    }
    if (kind >= 12 && kind <= 17) {
      const left = asWord(x);
      const identity =
        (kind === 12 && y.constant === 0xffffffff) || (kind === 17 && y.constant === 0);
      this.set(
        r,
        kind === 17 ? "u32" : "i32",
        identity ? left : [...left, ...asWord(y), bitwise[kind - 12]]
      );
    } else if (kind >= 6 && kind <= 11) {
      const useUnsigned =
        x.kind === "u32" && (y.kind === "u32" || (y.constant >= 0 && y.kind === "i32"));
      const table = useUnsigned
        ? unsigned
        : x.kind === "i32" && y.kind === "i32"
          ? signed
          : floating;
      const convert = table === floating ? asDouble : read;
      this.set(r, "bool", [...convert(x), ...convert(y), table[kind - 6]]);
    } else if (kind === 4) {
      const low =
        (x.kind === "i32" || x.kind === "u32") && y.constant > 0 && y.kind === "i32"
          ? {
              max: y.constant - 1,
              bytes: [...read(x), ...read(y), x.kind === "u32" ? op.remu : op.rem]
            }
          : undefined;
      this.set(
        r,
        "f64",
        [...asDouble(x), ...asDouble(y), op.call, mod],
        undefined,
        low
      );
    } else {
      requireStatic(kind >= 0 && kind < 4);
      this.set(
        r,
        "f64",
        [...asDouble(x), ...asDouble(y), arithmetic[kind]],
        undefined,
        project(kind, x, y)
      );
    }
  }
  address(words: Value, key: Value, store = false) {
    requireStatic(
      words.kind === "words" &&
        (key.kind === "u32" || key.kind === "i32" || (key.kind === "f64" && key.low))
    );
    const block = this.linker.block(words.id);
    // Check the original double before using its modulo-word projection.
    // A negative or large exact integer must not wrap into a valid index.
    const valid =
      key.kind === "f64"
        ? [
            ...read(key),
            ...double(0),
            op.fge,
            ...read(key),
            ...double(block.size),
            op.flt,
            op.and
          ]
        : [...read(key), ...integer(block.size), op.ltu];
    this.code.push(...valid, ...(store ? [] : [op.eqz]), op.if, 0x40);
    if (!store) {
      this.code.push(...integer(-1), op.call, fail, op.unreachable, op.end);
    }
    return {
      base: [...asWord(key), ...integer(2), op.shl],
      align: [2, ...index(block.offset)]
    };
  }
  get(r: number, obj: Value, key: Value) {
    if (obj.kind === "pointer" && key.kind === "string") {
      const field = this.linker.program.strings[key.id];
      if (field === "b") {
        this.regs[r] = { kind: "storage", id: obj.id };
      } else {
        requireStatic(field === "o");
        this.set(r, "f64", read(obj), undefined, obj.low);
      }
    } else if (obj.kind === "storage" && key.constant === 0) {
      this.regs[r] = { kind: "words", id: obj.id };
    } else {
      const { base, align } = this.address(obj, key);
      this.set(r, "u32", [...base, op.load, ...align]);
      this.packed.loads.set(this.regs[r], { words: obj, key });
    }
  }
  call(r: number, callee: Value, values: Value[]) {
    if (callee.kind === "imul") {
      requireStatic(values.length === 2 && values.every(numeric));
      this.set(r, "i32", [...asWord(values[0]), ...asWord(values[1]), op.mul]);
      return;
    }
    requireStatic(
      callee.kind === "function" &&
        values.every((v) => numeric(v) || v.kind === "pointer")
    );
    const fn = this.linker.compile(callee.id, values);
    this.depth = Math.max(this.depth, 1 + fn.depth);
    for (const binding of fn.bindings) {
      this.bindings.add(binding);
    }
    for (const m of fn.reads) {
      this.reads.add(m);
    }
    for (const m of fn.writes) {
      this.writes.add(m);
    }
    const bytes = [...values.flatMap(read), op.call, ...index(fn.index)];
    if (fn.result === "void" || fn.result === "storage") {
      this.code.push(...bytes);
      this.regs[r] = { kind: fn.result, id: fn.resultId };
    } else {
      this.set(r, fn.result, bytes, undefined, undefined, false);
    }
  }
  instruction(ins: number[]) {
    const [opcode, a, b, c, d] = ins;
    const { program, globals, functionId } = this.linker;
    if (
      opcode === OP.CLEAR ||
      opcode === OP.CALL ||
      opcode === OP.DIRECT ||
      (opcode !== OP.SET && opcode !== OP.LINE && this.regs[a])
    ) {
      this.packed.clear();
    }
    switch (opcode) {
      case OP.LINE:
        return;
      case truth: {
        const v = this.reg(b);
        this.set(a, "i32", v.kind === "bool" ? read(v) : [...isFalse(v), op.eqz]);
        return;
      }
      case OP.NUMBER: {
        const value = literal(b, c);
        // A nonnegative literal and an unsigned loop update share a word
        // register. Preserve the signed interpretation of negative literals.
        if (this.integerBody && value.kind === "i32" && value.constant >= 0) {
          value.kind = "u32";
        }
        this.set(a, value.kind, read(value));
        this.regs[a].constant = value.constant;
        return;
      }
      case OP.STRING:
        this.regs[a] = { kind: "string", id: b };
        return;
      case OP.UNDEFINED:
        this.regs[a] = { kind: "void" };
        return;
      case OP.CLEAR:
        this.regs.fill(undefined, a, a + b);
        return;
      case OP.ARGUMENT:
      case OP.LOCAL_GET: {
        const param = this.args[b];
        requireStatic(param);
        this.set(
          a,
          param.kind,
          [~b],
          param.id,
          wordSized(param) ? { max: 0xffffffff, bytes: [~b, op.call, word] } : undefined
        );
        return;
      }
      case OP.I32_ARGUMENT: {
        const param = this.args[b];
        requireStatic(param && param.kind === "u32");
        this.set(a, "u32", [~b]);
        return;
      }
      case OP.I32: {
        const x = this.reg(d);
        // A byte read may be undefined outside the array. Only bitwise
        // consumers coerce that result to the same zero as a Wasm i32 import.
        const bitwise = b >= ZX01.BAND && b <= ZX01.ASHR;
        requireStatic(numeric(x) || (bitwise && x.kind === "byte"));
        if (b === ZX01.CONVERT) {
          requireStatic(c === 3 || (c === 4 && machine(x) === I32));
          this.set(a, c === 3 ? "i32" : x.kind, c === 3 ? asWord(x) : read(x));
          return;
        }
        if (b === ZX01.NEG) {
          requireStatic(machine(x) === I32);
          this.set(a, "u32", [...integer(0), ...read(x), op.sub]);
          return;
        }
        const y = this.reg(ins[5]);
        requireStatic(numeric(y) || (bitwise && y.kind === "byte"));
        if (b === ZX01.COMPARE) {
          requireStatic(machine(x) === I32 && machine(y) === I32 && c >= 0 && c < 10);
          if (
            (c === 0 || c === 1) &&
            x.constant !== undefined &&
            y.constant !== undefined
          ) {
            const equal = (x.constant | 0) === (y.constant | 0);
            const result = Number(equal === (c === 0));
            this.set(a, "bool", integer(result));
            this.regs[a].constant = result;
            return;
          }
          // Predicates 6–9 compare Numbers without coercion in Runtime.i32.
          // A signed operand can be negative even when its bits fit a word.
          if (c >= 6 && (x.kind === "i32" || y.kind === "i32")) {
            this.set(a, "bool", [...asDouble(x), ...asDouble(y), floating[c - 4]]);
            return;
          }
          this.set(a, "bool", [
            ...read(x),
            ...read(y),
            c < 6 ? signed[c] : unsigned[c - 4]
          ]);
        } else {
          if (b === ZX01.SREM || b === ZX01.UREM || b === ZX01.UDIV) {
            // A positive constant divisor cannot trap. Signed division has
            // an additional overflow case and remains outside this subset.
            requireStatic(
              y.constant > 0 &&
                machine(y) === I32 &&
                (x.kind === "u32" || (b === ZX01.SREM && x.kind === "i32"))
            );
            this.set(a, "u32", [
              ...read(x),
              ...read(y),
              b === ZX01.UDIV ? op.divu : b === ZX01.SREM ? op.rem : op.remu
            ]);
            return;
          }
          const operations = new Map<number, number>([
            [ZX01.ADD, op.add],
            [ZX01.SUB, op.sub],
            [ZX01.MUL, op.mul],
            [ZX01.BAND, op.and],
            [ZX01.BOR, op.or],
            [ZX01.XOR, op.xor],
            [ZX01.SHL, op.shl],
            [ZX01.LSHR, op.shru],
            [ZX01.ASHR, op.shr]
          ]);
          const operation = operations.get(b);
          requireStatic(
            operation !== undefined && machine(x) === I32 && machine(y) === I32
          );
          this.set(a, "u32", [...read(x), ...read(y), operation]);
        }
        return;
      }
      case OP.TYPED_CONVERT: {
        const x = this.reg(ins[5]);
        requireStatic(b === 10 && numeric(x));
        this.set(a, "u32", asWord(x));
        return;
      }
      case OP.TYPED_SELECT: {
        const yes = this.reg(c),
          no = this.reg(d);
        requireStatic(yes.kind === no.kind && (numeric(yes) || yes.kind === "bool"));
        this.set(a, yes.kind, [
          ...read(yes),
          ...read(no),
          ...isFalse(this.reg(b)),
          op.eqz,
          op.select
        ]);
        return;
      }
      case OP.TYPED_LOAD: {
        const address = this.reg(c);
        requireStatic(this.linker.linear && b >= 0 && b <= 4 && address.kind === "u32");
        this.set(
          a,
          b === 0 ? "byte" : "u32",
          [...integer(b), ...read(address), op.call, load],
          undefined,
          undefined,
          false
        );
        return;
      }
      case OP.TYPED_STORE: {
        const address = this.reg(b),
          value = this.reg(c);
        requireStatic(
          this.linker.linear &&
            a >= 0 &&
            a <= 2 &&
            address.kind === "u32" &&
            numeric(value) &&
            machine(value) === I32
        );
        this.code.push(...integer(a), ...read(address), ...read(value), op.call, store);
        return;
      }
      case OP.TYPED_UNBOX:
      case OP.MOVE: {
        const src = this.reg(opcode === OP.MOVE ? b : c);
        // A typed TypeScript expression checks its result before use. The
        // check is redundant only if the incoming kind already proves it.
        if (opcode === OP.TYPED_UNBOX) {
          requireStatic(
            (b === ZX01_TYPE.F64 && numeric(src)) ||
              (b === ZX01_TYPE.BOOL && src.kind === "bool")
          );
        }
        if (
          numeric(src) ||
          src.kind === "byte" ||
          src.kind === "bool" ||
          src.kind === "pointer"
        ) {
          // Copy both representations into the destination's own locals, even
          // when a loop or branch widens the destination to f64.
          this.set(a, src.kind, read(src), src.id, src.low);
          this.regs[a].constant = src.constant;
        } else {
          this.regs[a] = src;
        }
        return;
      }
      case OP.GLOBAL_GET: {
        // A C module's initialized base address can be folded only while
        // the same binding is checked on entry to the entire graph.
        const value = globals[b]?.[c];
        const id = functionId(value);
        if (
          id !== undefined ||
          (typeof value === "number" && Object.is(value, value >>> 0))
        ) {
          const key = b + ":" + c;
          if (!this.linker.bindings.has(key)) {
            this.linker.bindings.set(key, { module: b, slot: c, value });
          }
          this.bindings.add(this.linker.bindings.get(key));
          if (id !== undefined) {
            this.regs[a] = { kind: "function", id };
          } else {
            this.set(a, "u32", integer(value));
            this.regs[a].constant = value;
          }
        } else {
          requireStatic(c === 0);
          this.linker.block(b);
          this.reads.add(b);
          this.regs[a] = { kind: "storage", id: b };
        }
        return;
      }
      case OP.BUILTIN:
        requireStatic(b === 77);
        this.regs[a] = { kind: "imul" };
        return;
      case OP.CALL:
        this.call(
          a,
          this.reg(b),
          ins.slice(3).map((i) => this.reg(i))
        );
        return;
      case OP.DIRECT:
        this.call(
          a,
          { kind: "function", id: b },
          ins.slice(3).map((i) => this.reg(i))
        );
        return;
      case OP.CLOSURE:
        requireStatic(ins.length === 3 && program.functions[b]?.captures === 0);
        this.regs[a] = { kind: "function", id: b };
        return;
      case OP.OBJECT: {
        requireStatic(
          (ins.length === 6 ||
            (ins.length === 8 &&
              program.strings[ins[6]] === "s" &&
              this.reg(ins[7]).kind === "string")) &&
            program.strings[b] === "b" &&
            program.strings[d] === "o"
        );
        const storage = this.reg(c),
          offset = this.reg(ins[5]);
        requireStatic(storage.kind === "storage" && numeric(offset));
        this.set(a, "pointer", asDouble(offset), storage.id, projection(offset));
        return;
      }
      case OP.GET:
        this.get(a, this.reg(b), this.reg(c));
        return;
      case OP.SET: {
        const words = this.reg(a),
          value = this.reg(c);
        requireStatic(
          value.kind === "u32" || (value.kind === "i32" && value.constant >= 0)
        );
        requireStatic(words.kind === "words");
        const key = this.reg(b);
        const byte = this.packed.store(words, key, value);
        this.writes.add(words.id);
        if (byte) {
          const block = this.linker.block(words.id);
          this.code.push(
            ...asWord(byte.offset),
            ...asWord(byte.value),
            op.storeByte,
            0,
            ...index(block.offset)
          );
        } else {
          const { base, align } = this.address(words, key, true);
          this.code.push(...base, ...read(value), op.store, ...align, op.end);
        }
        this.packed.clear();
        return;
      }
      case OP.ARITH: {
        const left = this.reg(c),
          right = this.reg(d);
        this.binary(a, b, left, right);
        if (a !== c && a !== d) {
          this.packed.ops.set(this.regs[a], { kind: b, left, right });
        }
        return;
      }
      case OP.UNARY: {
        const x = this.reg(c);
        if (b === 0 && (x.kind === "storage" || x.kind === "pointer")) {
          this.regs[a] = { kind: "bool", constant: 0 };
          return;
        }
        if (b === 0) {
          this.set(a, "bool", isFalse(x));
          return;
        }
        requireStatic(numeric(x));
        if (b === 1) {
          const input = projection(x);
          this.set(
            a,
            "f64",
            [...asDouble(x), op.neg],
            undefined,
            input
              ? { max: input.max, bytes: [...integer(0), ...input.bytes, op.sub] }
              : undefined
          );
        } else if (b === 2) {
          this.set(a, x.kind, read(x));
        } else {
          requireStatic(b === 3);
          this.set(a, "i32", [...asWord(x), ...integer(-1), op.xor]);
          if (a !== c) {
            this.packed.complements.set(this.regs[a], x);
          }
        }
        return;
      }
      case OP.BRANCH: {
        const condition = this.reg(a);
        if (condition.constant === undefined) {
          this.jump(b, condition);
        } else if (!condition.constant) {
          this.jump(b);
        }
        return;
      }
      case OP.JUMP:
        this.jump(a);
        return;
      case OP.RETURN: {
        const value = this.reg(a);
        requireStatic(
          numeric(value) || value.kind === "void" || value.kind === "storage"
        );
        const kind =
          value.kind === "void" || value.kind === "storage"
            ? value.kind
            : !this.widen.has(-1) && (value.kind === "i32" || value.kind === "u32")
              ? value.kind
              : "f64";
        if (
          this.result &&
          this.result !== kind &&
          numeric(value) &&
          this.result !== "void"
        ) {
          this.widen.add(-1);
          throw retry;
        }
        requireStatic(
          !this.result ||
            (this.result === kind && (kind !== "storage" || this.resultId === value.id))
        );
        this.result = kind;
        this.resultId = value.id;
        if (numeric(value)) {
          this.code.push(...(kind === "f64" ? asDouble(value) : read(value)));
        }
        this.code.push(op.ret);
        this.live = false;
        return;
      }
      case OP.THROW: {
        const message = this.reg(a);
        requireStatic(message.kind === "string");
        this.code.push(...integer(message.id), op.call, fail, op.unreachable);
        this.live = false;
        return;
      }
      default:
        throw unsupported;
    }
  }
  emit(): Kernel {
    const code = this.linker.instructions.get(this.id);
    const flow = blocks(code);
    requireStatic(flow);
    for (this.pc = 0; this.pc <= code.length; this.pc++) {
      const pc = this.pc;
      if (flow.targets.has(pc)) {
        this.joins.add(this.code.length);
        this.packed.clear();
      }
      const incoming = this.targets.get(pc);
      if (incoming) {
        if (this.live) {
          this.merge(pc, true);
        }
        this.regs = incoming.slice();
        this.live = true;
      }
      for (const label of flow.before[pc]) {
        this.label(label);
        if (label.kind === "loop" && this.live) {
          for (let r = 0; r < this.regs.length; r++) {
            // The back edge is emitted after the body. Use the common
            // representation before compiling any reads at the header.
            this.regs[r] = widened(this.regs[r]);
            if (this.unknown.has(pc * 512 + r)) {
              this.regs[r] = undefined;
            } else if (this.varying.has(pc * 512 + r)) {
              const value = this.regs[r];
              this.regs[r] =
                value?.local !== undefined
                  ? { kind: value.kind, id: value.id, local: value.local }
                  : undefined;
            }
          }
          this.targets.set(pc, this.regs.slice());
        }
      }
      if (this.live && pc < code.length) {
        this.instruction(code[pc]);
      }
    }
    if (!this.result && !this.live) {
      this.result = "void";
    }
    requireStatic(this.result && !this.live && !this.labels.length);
    this.code.push(op.unreachable);
    const index = this.linker.wasm.add({
      params: this.args.map(machine),
      result:
        this.result === "void" || this.result === "storage"
          ? 0
          : this.result === "i32" || this.result === "u32"
            ? I32
            : F64,
      ...this.finish()
    });
    return {
      index,
      result: this.result,
      resultId: this.resultId,
      bindings: this.bindings,
      reads: this.reads,
      writes: this.writes,
      depth: this.depth
    };
  }
}

// Link only after initialization, when all static allocations and function
// identities are known. A graph must stay within the guest's call-depth limit.
export function linkNumeric(
  program: ZxProgram,
  globals: any[][],
  functionId: (value: unknown) => number | undefined,
  candidates: number[],
  proxies: WeakSet<object>,
  linear?: LinearMemory
) {
  const linker = new Linker(program, globals, functionId, proxies, linear);
  const roots = new Map<number, Kernel>();
  // The compiler already examined the opcodes. Don't unpack cold functions
  // merely to discover whether they have numeric instructions.
  for (const id of candidates) {
    if (linker.budget < 0) {
      break;
    }
    const fn = program.functions[id];
    try {
      const args: Value[] = fn.parameters.map((_, i) => ({
        kind: fn.code.some(
          ([opcode, , parameter]) => opcode === OP.I32_ARGUMENT && parameter === i
        )
          ? "u32"
          : "i32"
      }));
      const kernel = linker.compile(id, args);
      requireStatic(kernel.result !== "storage");
      linker.wasm.exports.set(id, kernel.index);
      roots.set(id, kernel);
    } catch (error) {
      if (error !== unsupported) {
        throw error;
      }
    }
  }
  if (!roots.size) {
    return;
  }
  const exports = linker.wasm.instantiate(
    Math.ceil(linker.bytes / 65536),
    program.strings,
    linear
  );
  const memory = exports.memory as WebAssembly.Memory;
  for (const block of linker.storage.values()) {
    block.view = new Uint32Array(memory.buffer, block.offset, block.size);
  }
  const calls: ((args: IArguments, depth: number) => number | void | false)[] = [];
  for (const [id, kernel] of roots) {
    const entry = exports[id] as Function;
    // Preserve the identity of existing typed arrays, including C pointers
    // shared with ordinary ZX frames. Synchronize once per entry to the whole
    // call graph. A thrown guest error must still publish preceding stores.
    const inputs = Array.from(kernel.reads, (m) => linker.storage.get(m));
    const outputs = Array.from(kernel.writes, (m) => linker.storage.get(m));
    const arity = program.functions[id].arity;
    const bindings = [...kernel.bindings];
    const wordArgs = new Set(
      program.functions[id].code
        .filter(([opcode]) => opcode === OP.I32_ARGUMENT)
        .map(([, , i]) => i)
    );
    calls[id] = (args, depth) => {
      if (depth + kernel.depth > 512) {
        return false;
      }
      for (let i = 0; i < arity; i++) {
        if (
          typeof args[i] !== "number" ||
          !Object.is(args[i], wordArgs.has(i) ? args[i] >>> 0 : args[i] | 0)
        ) {
          return false;
        }
      }
      for (const { module, slot, value } of bindings) {
        if (!Object.is(globals[module][slot], value)) {
          return false;
        }
      }
      for (const { module, outer, words, buffer, size, view } of inputs) {
        if (
          globals[module][0] !== outer ||
          Object.getOwnPropertyDescriptor(outer, "0")?.value !== words
        ) {
          return false;
        }
        if (typedLength.call(words) !== size || typedBuffer.call(words) !== buffer) {
          return false;
        }
        copyTyped.call(view, words);
      }
      try {
        const result = entry.apply(undefined, args);
        return kernel.result === "u32" ? result >>> 0 : result;
      } finally {
        for (const { words, view } of outputs) {
          copyTyped.call(words, view);
        }
      }
    };
  }
  return calls;
}
