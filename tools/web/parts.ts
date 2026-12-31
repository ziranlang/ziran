import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { OP, type ZxProgram } from "../../src/zx/format.ts";
import { VALUE_BUILTIN } from "../../src/zx/opcodes.ts";

// Cuts what a program can never reach out of the web engine.
//
// The C source marks code that only some programs need (zx-runtime's parts.h). A mark is
// a store of one constant, so it survives the C compiler and wasm-opt, and names some
// of the image's own numbers: operations, built-in functions or methods. The image says
// which of them it uses. Other places ask whether a kind of value exists, by a load
// from an address that no memory has. It does when code that can run makes a value of
// it. In the same way a pointer is equal to a function only if code that can run takes
// that function's address. Both are found by following the calls: a function that was
// told "no" is looked at again once the answer changes.

/** The engine is linked twice, with its function table at each of these places. All that
 *  differs are the addresses of functions, so join() knows every one of them. The finished
 *  table begins at 1 as usual. */
export const TABLE_BASES = [1281301, 1346837];
const TABLE_BASE = TABLE_BASES[0];
/** Sections that join() adds: where the addresses are, and the names of functions. */
const ADDRESSES = "zx-addresses";
const NAMES = "zx-names";

const MARK = 0x5a000000;
const ASK = 0x5a800000;

/** The code behind the first four runs only with one of these numbers. */
const Rule = {
  Operations: 0,
  Builtins: 1,
  Methods: 2,
  Values: 3
};
/** Added to a rule: the code behind the mark makes what it names. */
const MAKES = 4 << 20;

const ALL_BUILTINS = 0xfff;

/** Answers are kept by number: the rule and one of its numbers, or a function. */
const fact = (rule: number, number: number) => (rule << 12) | number;
/** Something can make any built-in function. */
const ANY: Record<number, number[]> = {
  [Rule.Builtins]: [fact(Rule.Builtins, ALL_BUILTINS)]
};
const address = (index: number) => 0x10000 + index;

export interface Uses {
  operations: Set<number>;
  builtins: Set<number>;
  methods: Set<number>;
  /** Kinds of values that come from outside the program. */
  values: Set<number>;
}

const Op = {
  Unreachable: 0x00,
  Block: 0x02,
  Loop: 0x03,
  If: 0x04,
  Else: 0x05,
  Try: 0x06,
  Catch: 0x07,
  Throw: 0x08,
  Rethrow: 0x09,
  ThrowRef: 0x0a,
  End: 0x0b,
  Br: 0x0c,
  BrIf: 0x0d,
  BrTable: 0x0e,
  Return: 0x0f,
  Call: 0x10,
  CallIndirect: 0x11,
  ReturnCall: 0x12,
  ReturnCallIndirect: 0x13,
  Delegate: 0x18,
  CatchAll: 0x19,
  Drop: 0x1a,
  Select: 0x1b,
  SelectTyped: 0x1c,
  TryTable: 0x1f,
  LocalGet: 0x20,
  LocalSet: 0x21,
  LocalTee: 0x22,
  GlobalGet: 0x23,
  GlobalSet: 0x24,
  I32Load8: 0x2d,
  I32Store: 0x36,
  I32Const: 0x41,
  I64Const: 0x42,
  F32Const: 0x43,
  F64Const: 0x44,
  I32Eqz: 0x45,
  I32Eq: 0x46,
  I32Ne: 0x47,
  I32Add: 0x6a,
  I32And: 0x71,
  I32Or: 0x72,
  RefNull: 0xd0,
  RefFunc: 0xd2
};

function isUnary(op: number) {
  return (
    op === 0x50 ||
    (op >= 0x67 && op <= 0x69) ||
    (op >= 0x79 && op <= 0x7b) ||
    (op >= 0x8b && op <= 0x91) ||
    (op >= 0x99 && op <= 0x9f) ||
    (op >= 0xa7 && op <= 0xc4) ||
    op === 0xd1
  );
}

class Reader {
  at: number;
  readonly bytes: Uint8Array;
  constructor(bytes: Uint8Array, at = 0) {
    this.bytes = bytes;
    this.at = at;
  }
  unsigned() {
    let value = 0;
    for (let shift = 0; ; shift += 7) {
      const byte = this.bytes[this.at++];
      value += (byte & 127) * 2 ** shift;
      if (byte < 128) {
        return value;
      }
    }
  }
  signed() {
    let value = 0;
    for (let shift = 0; ; shift += 7) {
      const byte = this.bytes[this.at++];
      value |= (byte & 127) << shift;
      if (byte < 128) {
        return shift < 25 && byte & 64 ? value | (-1 << (shift + 7)) : value;
      }
    }
  }
  name() {
    const size = this.unsigned();
    this.at += size;
    return this.bytes.subarray(this.at - size, this.at);
  }
  skipNumber() {
    while (this.bytes[this.at++] >= 128) {}
  }
  blockType() {
    // A value type is one byte, a type index a number that is not negative.
    this.skipNumber();
  }
  /** The offset of a load or store. */
  memory() {
    if (this.unsigned() & 64) {
      this.skipNumber();
    }
    return this.unsigned();
  }
}

class Writer {
  bytes: Uint8Array<ArrayBuffer>;
  at = 0;
  constructor(size: number) {
    this.bytes = new Uint8Array(size);
  }
  room(size: number) {
    if (this.at + size > this.bytes.length) {
      const bytes = new Uint8Array(Math.max(this.bytes.length * 2, this.at + size));
      bytes.set(this.bytes);
      this.bytes = bytes;
    }
  }
  byte(value: number) {
    this.room(1);
    this.bytes[this.at++] = value;
  }
  copy(from: Uint8Array, start = 0, end = from.length) {
    this.room(end - start);
    if (end - start < 16) {
      for (let i = start; i < end; i++) {
        this.bytes[this.at++] = from[i];
      }
    } else {
      this.bytes.set(from.subarray(start, end), this.at);
      this.at += end - start;
    }
  }
  unsigned(value: number) {
    while (value > 127) {
      this.byte((value % 128) | 128);
      value = Math.floor(value / 128);
    }
    this.byte(value);
  }
  signed(value: number) {
    for (;;) {
      const byte = value & 127;
      value >>= 7;
      if ((value === 0 && !(byte & 64)) || (value === -1 && byte & 64)) {
        return this.byte(byte);
      }
      this.byte(byte | 128);
    }
  }
  /** A section of our own. */
  section(name: string, content: Uint8Array) {
    const title = new TextEncoder().encode(name);
    this.byte(0);
    this.unsigned(content.length + title.length + 1);
    this.unsigned(title.length);
    this.copy(title);
    this.copy(content);
  }
  done() {
    return this.bytes.subarray(0, this.at);
  }
}

interface Body {
  start: number;
  /** Where the instructions begin, after the locals. */
  code: number;
  end: number;
}

interface Frame {
  op: number;
  /** A live branch leads to its end, or an arm of it falls through. */
  reached: boolean;
  otherwise: boolean;
  /** An if whose condition is known, which is now a block with one arm. */
  known?: boolean;
}

/** A value on the stack: where its instructions begin in the output, its number if
    that is known, and whether leaving them out loses nothing else. */
interface Entry {
  at: number;
  value?: number;
  pure: boolean;
  /** It is 0 or 1. */
  condition?: boolean;
}

interface Kept {
  body: Uint8Array;
  calls: number[];
  makes: number[];
  /** Answers that were no. */
  refused: number[];
}

interface Section {
  id: number;
  start: number;
  end: number;
}

const text = new TextDecoder();

function sections(bytes: Uint8Array) {
  const found: Section[] = [];
  const reader = new Reader(bytes, 8);
  while (reader.at < bytes.length) {
    const id = bytes[reader.at++];
    const size = reader.unsigned();
    found.push({ id, start: reader.at, end: reader.at + size });
    reader.at += size;
  }
  return found;
}

interface Segment {
  /** Where its bytes are in the file, and in the memory unless the program copies them. */
  start: number;
  end: number;
  address?: number;
  /** What stands before its size. */
  head: Uint8Array;
}

function segments(bytes: Uint8Array, start: number) {
  const reader = new Reader(bytes, start);
  const found: Segment[] = [];
  for (let count = reader.unsigned(); count > 0; count--) {
    const from = reader.at;
    let address: number | undefined;
    if (reader.unsigned() === 0) {
      reader.at++;
      address = reader.signed();
      reader.at++;
    }
    const head = bytes.subarray(from, reader.at);
    const size = reader.unsigned();
    found.push({ start: reader.at, end: reader.at + size, address, head });
    reader.at += size;
  }
  return found;
}

/** The word whose third byte is there. The data leaves out many zeros. */
function wordAt(bytes: Uint8Array, at: number, { start, end }: Segment) {
  return [1, 0, -1, -2].reduce((sum, k) => {
    const from = at + k;
    return sum * 256 + (from >= start && from < end ? bytes[from] : 0);
  }, 0);
}

/** The engine that was linked twice, with SYMBOLS, the names that Emscripten writes for
 *  its functions. It also says where all addresses of functions are. */
export function join(first: Uint8Array, second: Uint8Array, symbols: string) {
  const all = sections(first);
  const others = sections(second);
  const distance = TABLE_BASES[1] - TABLE_BASES[0];
  const list = all.find(({ id }) => id === 9)!;
  const size = new Reader(first, list.start + 3);
  size.skipNumber();
  size.at++;
  const count = size.unsigned();
  const data = all.flatMap(({ id, start }) =>
    id === 11 ? segments(first, start) : []
  );
  const found: number[] = [];
  const odd = (at: number) =>
    Error(`the engine's two links differ at ${at.toString(16)} in another way`);
  if (all.length !== others.length || first.length !== second.length) {
    throw odd(0);
  }
  for (const [i, { id, start, end }] of all.entries()) {
    if (id !== others[i].id || start !== others[i].start || end !== others[i].end) {
      throw odd(start);
    }
    // The table itself only begins elsewhere.
    for (let at = start; id !== 4 && id !== 9 && at < end; at++) {
      if (first[at] === second[at]) {
        continue;
      }
      let place = at;
      let one = -1;
      let other = -1;
      if (id === 11) {
        // Only the third byte of an address differs.
        const segment = data.find((one) => at >= one.start && at < one.end);
        if (segment) {
          [one, other] = [first, second].map((bytes) => wordAt(bytes, at, segment));
        }
      } else if (id === 10) {
        while (first[place - 1] >= 128) {
          place--;
        }
        const reader = new Reader(first, place);
        [one, other] = [reader.signed(), new Reader(second, place).signed()];
        place--;
        at = first[place] === Op.I32Const ? reader.at - 1 : -1;
      }
      const index = one - TABLE_BASE;
      if (at < 0 || other - one !== distance || index < 0 || index >= count) {
        throw odd(place);
      }
      found.push(place);
    }
  }
  const out = new Writer(first.length + symbols.length + 2 * found.length + 64);
  out.copy(first);
  const places = new Writer(2 * found.length);
  found.forEach((at, i) => places.unsigned(at - (found[i - 1] ?? 0)));
  out.section(ADDRESSES, places.done());
  out.section(NAMES, new TextEncoder().encode(symbols.trim()));
  return out.done();
}

/** One engine, read once for any number of programs. */
export class Engine {
  private readonly bytes: Uint8Array;
  private readonly sections: Section[];
  private readonly bodies: Body[] = [];
  private readonly elements: number[] = [];
  private readonly roots: number[] = [];
  private segments: { head: Uint8Array; at: number; data: Uint8Array }[] = [];
  /** Functions whose addresses the data holds. */
  private named = new Set<number>();
  private imported = 0;
  /** The function that reports a missing part. */
  private missing = -1;
  /** Where the numbers are that are addresses, in the code and in the data. */
  private readonly addresses = new Set<number>();
  private readonly names = new Map<number, string>();
  /** Bodies with position-independent code, where any small number can be one of the
   *  table's places. */
  readonly relative = new Set<Body>();

  constructor(bytes: Uint8Array) {
    this.bytes = bytes;
    this.sections = sections(bytes);
    // The data needs the addresses, which come last.
    for (const own of [true, false]) {
      for (const { id, start, end } of this.sections) {
        if ((id === 0) === own) {
          this.read(id, new Reader(bytes, start), end);
        }
      }
    }
    if (this.missing < 0) {
      throw Error("this engine has no parts");
    }
    if (!this.addresses.size) {
      throw Error("this engine does not say where its addresses are");
    }
    const first = this.name(this.elements[0]);
    if (first !== "zx_table_first") {
      throw Error(`the engine's function table begins with ${first}`);
    }
    this.findRelative();
  }

  name(index: number) {
    return this.names.get(index) ?? `function ${index}`;
  }

  /** Finds position-independent code by the beginning of the table, which no other code
   *  uses. */
  private findRelative() {
    for (const at of this.addresses) {
      const body = this.bodies.findIndex((one) => at >= one.code && at < one.end);
      const reader = new Reader(this.bytes, at + 1);
      const index = this.imported + body;
      if (body < 0 || reader.signed() !== TABLE_BASE || index === this.elements[0]) {
        continue;
      }
      // Added to the place of a function here, or kept for that in a local.
      const next = this.bytes[reader.at];
      if (next === Op.I32Add) {
        continue;
      }
      if (![Op.LocalSet, Op.LocalTee, Op.LocalGet, Op.I32Const].includes(next)) {
        throw Error(`cannot tell which functions ${this.name(index)} calls`);
      }
      this.relative.add(this.bodies[body]);
    }
  }

  private read(id: number, reader: Reader, end: number) {
    const { bytes } = this;
    if (id === 0) {
      const name = text.decode(reader.name());
      if (name === ADDRESSES) {
        for (let at = 0; reader.at < end;) {
          this.addresses.add((at += reader.unsigned()));
        }
      } else if (name === NAMES) {
        for (const line of text.decode(bytes.subarray(reader.at, end)).split("\n")) {
          const colon = line.indexOf(":");
          this.names.set(Number(line.slice(0, colon)), line.slice(colon + 1));
        }
      }
    } else if (id === 2) {
      for (let count = reader.unsigned(); count > 0; count--) {
        reader.name();
        reader.name();
        const kind = bytes[reader.at++];
        if (kind === 0) {
          this.imported++;
          reader.skipNumber();
        } else if (kind === 3) {
          reader.at += 2;
        } else if (kind === 4) {
          reader.at++;
          reader.skipNumber();
        } else {
          reader.at += kind === 1 ? 1 : 0;
          const flags = bytes[reader.at++];
          reader.skipNumber();
          if (flags & 1) {
            reader.skipNumber();
          }
        }
      }
    } else if (id === 7) {
      for (let count = reader.unsigned(); count > 0; count--) {
        const name = text.decode(reader.name());
        const kind = bytes[reader.at++];
        const index = reader.unsigned();
        if (kind === 0) {
          this.roots.push(index);
          if (name === "zx_part_missing") {
            this.missing = index;
          }
        }
      }
    } else if (id === 8) {
      this.roots.push(reader.unsigned());
    } else if (id === 9) {
      if (reader.unsigned() !== 1 || reader.unsigned() !== 0) {
        throw Error("this engine has more than one function table");
      }
      if (bytes[reader.at++] !== Op.I32Const || reader.signed() !== TABLE_BASE) {
        throw Error("this engine's function table begins elsewhere");
      }
      reader.at++;
      for (let count = reader.unsigned(); count > 0; count--) {
        this.elements.push(reader.unsigned());
      }
    } else if (id === 11) {
      ({ segments: this.segments, named: this.named } = this.readData(reader.at));
    } else if (id === 10) {
      for (let count = reader.unsigned(); count > 0; count--) {
        const size = reader.unsigned();
        const start = reader.at;
        for (let groups = reader.unsigned(); groups > 0; groups--) {
          reader.skipNumber();
          reader.at++;
        }
        this.bodies.push({ start, code: reader.at, end: start + size });
        reader.at = start + size;
      }
      if (reader.at !== end) {
        throw Error("this engine's code does not end where it should");
      }
    }
  }

  /** The numbers a mark names. */
  private *facts(mark: number) {
    const rule = (mark >> 20) & 15;
    const first = (mark >> 8) & 0xfff;
    for (let i = 0; i <= (mark & 0xff); i++) {
      yield fact(rule, first + i);
    }
  }

  /** The body without what cannot run, and what it leads to. */
  private cut(body: Body, known: Set<number>): Kept {
    const { bytes } = this;
    const out = new Writer(body.end - body.start + 16);
    const reader = new Reader(bytes, body.code);
    const calls: number[] = [];
    const makes: number[] = [];
    const refused: number[] = [];
    // Whether one of these holds.
    const holds = (...facts: number[]) => {
      if (facts.some((one) => known.has(one))) {
        return true;
      }
      refused.push(...facts);
      return false;
    };
    const frames: Frame[] = [{ op: Op.Block, reached: false, otherwise: false }];
    const elements = this.elements.length;
    // Blocks inside code that is left out, while DEAD.
    let dead = false;
    let inside = 0;
    const relative = this.relative.has(body);
    // What is known of the values on the stack, the last one on top.
    let stack: Entry[] = [];
    const push = (at: number, value?: number) => stack.push({ at, value, pure: true });
    const changes = () => stack.forEach((entry) => (entry.pure = false));
    // Takes COUNT values and leaves their result.
    const combine = (count: number, condition = false) => {
      const taken = stack.splice(Math.max(stack.length - count, 0));
      if (taken.length === count) {
        const pure = taken.every((entry) => entry.pure);
        stack.push({ at: taken[0].at, pure, condition });
      }
    };
    // Leaves the value on top out again.
    const forget = () => {
      const entry = stack.pop()!;
      if (entry.pure) {
        out.at = entry.at;
      } else {
        out.byte(Op.Drop);
      }
    };
    const branch = (depth: number) => {
      const frame = frames[frames.length - 1 - depth];
      if (frame.op !== Op.Loop) {
        frame.reached = true;
      }
    };
    out.copy(bytes, body.start, body.code);
    while (reader.at < body.end) {
      const start = reader.at;
      const op = bytes[reader.at++];
      const top: Entry | undefined = dead ? undefined : stack[stack.length - 1];
      let leaves = false;
      switch (op) {
        case Op.Block:
        case Op.Loop:
        case Op.If:
        case Op.Try:
        case Op.TryTable:
          reader.blockType();
          if (dead) {
            inside++;
          } else if (op === Op.If && top?.value !== undefined) {
            const known: boolean = top.value !== 0;
            forget();
            stack = [];
            out.byte(Op.Block);
            out.copy(bytes, start + 1, reader.at);
            frames.push({ op: Op.Block, reached: false, otherwise: false, known });
            dead = !known;
            continue;
          } else {
            frames.push({ op, reached: false, otherwise: false });
          }
          stack = [];
          if (op === Op.TryTable) {
            for (let count = reader.unsigned(); count > 0; count--) {
              const kind = bytes[reader.at++];
              if (kind < 2) {
                reader.skipNumber();
              }
              const depth = reader.unsigned();
              if (!dead) {
                branch(depth + 1);
              }
            }
          }
          break;
        case Op.Catch:
        case Op.CatchAll:
        case Op.Else: {
          if (op === Op.Catch) {
            reader.skipNumber();
          }
          if (dead && inside) {
            break;
          }
          const frame = frames[frames.length - 1];
          frame.reached ||= !dead;
          frame.otherwise = true;
          stack = [];
          dead = frame.known === true;
          if (frame.known !== undefined) {
            continue;
          }
          break;
        }
        case Op.Delegate:
        case Op.End: {
          if (op === Op.Delegate) {
            reader.skipNumber();
          }
          if (dead && inside) {
            inside--;
            break;
          }
          const frame = frames.pop()!;
          const skipped =
            (frame.op === Op.If || frame.known === false) && !frame.otherwise;
          const reached = !dead || frame.reached || skipped;
          dead = false;
          stack = [];
          out.copy(bytes, start, reader.at);
          if (!reached && frames.length) {
            // Whatever the block should have left, nothing after it is reached.
            out.byte(Op.Unreachable);
            dead = true;
          }
          continue;
        }
        case Op.Br:
        case Op.BrIf: {
          const depth = reader.unsigned();
          if (dead) {
            break;
          }
          leaves = op === Op.Br;
          if (!leaves && top) {
            if (top.value === undefined) {
              stack.pop();
            } else {
              forget();
              if (top.value !== 0) {
                branch(depth);
                out.byte(Op.Br);
                out.unsigned(depth);
                dead = true;
              }
              continue;
            }
          }
          branch(depth);
          break;
        }
        case Op.BrTable:
          for (let count = reader.unsigned(); count >= 0; count--) {
            const depth = reader.unsigned();
            if (!dead) {
              branch(depth);
            }
          }
          leaves = true;
          break;
        case Op.Unreachable:
        case Op.Return:
        case Op.ThrowRef:
          leaves = true;
          break;
        case Op.Throw:
        case Op.Rethrow:
          reader.skipNumber();
          leaves = true;
          break;
        case Op.Call:
        case Op.ReturnCall:
        case Op.RefFunc: {
          const target = reader.unsigned();
          if (!dead) {
            calls.push(target);
          }
          stack = [];
          leaves = op === Op.ReturnCall;
          break;
        }
        case Op.CallIndirect:
        case Op.ReturnCallIndirect:
          reader.skipNumber();
          reader.skipNumber();
          stack = [];
          leaves = op === Op.ReturnCallIndirect;
          break;
        case Op.SelectTyped:
          for (let count = reader.unsigned(); count > 0; count--) {
            reader.at++;
          }
          stack = [];
          break;
        case Op.Select: {
          const [first, second] = stack.slice(-3);
          if (!dead && stack.length > 2 && top!.value !== undefined && top!.pure) {
            if (top!.value !== 0 && second.pure) {
              out.at = second.at;
              stack.length -= 2;
              continue;
            } else if (top!.value === 0 && first.pure) {
              out.bytes.copyWithin(first.at, second.at, top!.at);
              out.at = first.at + top!.at - second.at;
              stack.length -= 3;
              stack.push({ ...second, at: first.at });
              continue;
            }
          }
          combine(3);
          break;
        }
        case Op.Drop:
          stack.pop();
          changes();
          break;
        case Op.I32Const: {
          const value = reader.signed();
          if (dead) {
            break;
          }
          // Any other use of such a number is an ordinary constant.
          const stored = bytes[reader.at] === Op.I32Store && !bytes[reader.at + 2];
          if (value >= MARK && value < ASK && top?.value === 0 && stored) {
            reader.at++;
            reader.memory();
            forget();
            if (value & MAKES) {
              makes.push(...this.facts(value - MAKES));
            } else if (
              !holds(...this.facts(value), ...(ANY[(value >> 20) & 15] ?? []))
            ) {
              out.byte(Op.I32Const);
              out.signed(value - MARK);
              out.byte(Op.Call);
              out.unsigned(this.missing);
              out.byte(Op.Unreachable);
              calls.push(this.missing);
              dead = true;
            }
            continue;
          }
          if (this.addresses.has(start)) {
            const target = this.elements[value - TABLE_BASE];
            const next = bytes[reader.at];
            // The offset can be computed before the base, including by a select.
            if (value === TABLE_BASE && next === Op.I32Add) {
              for (let slot = 1; slot < elements; slot++) {
                makes.push(address(this.elements[slot]));
                calls.push(this.elements[slot]);
              }
            }
            if (top && (next === Op.I32Eq || next === Op.I32Ne)) {
              if (!holds(address(target))) {
                reader.at++;
                forget();
                push(out.at, next === Op.I32Eq ? 0 : 1);
                out.byte(Op.I32Const);
                out.byte(next === Op.I32Eq ? 0 : 1);
                continue;
              }
            } else {
              makes.push(address(target));
              calls.push(target);
            }
            push(out.at);
            out.byte(Op.I32Const);
            out.signed(value - TABLE_BASE + 1);
            continue;
          }
          if (relative && value > 0 && value < elements) {
            makes.push(address(this.elements[value]));
            calls.push(this.elements[value]);
          }
          push(out.at, value);
          break;
        }
        case Op.I64Const:
        case Op.LocalGet:
        case Op.GlobalGet:
        case Op.RefNull:
          reader.skipNumber();
          push(out.at);
          break;
        case Op.F32Const:
          reader.at += 4;
          push(out.at);
          break;
        case Op.F64Const:
          reader.at += 8;
          push(out.at);
          break;
        case Op.LocalSet:
        case Op.GlobalSet:
          reader.skipNumber();
          stack.pop();
          changes();
          break;
        case Op.LocalTee:
          reader.skipNumber();
          changes();
          break;
        case Op.I32Eqz:
          if (top?.value !== undefined && top.pure) {
            out.at = top.at;
            top.value = top.value === 0 ? 1 : 0;
            out.byte(Op.I32Const);
            out.signed(top.value);
            continue;
          }
          combine(1, true);
          break;
        case Op.I32And:
        case Op.I32Or: {
          const under = stack[stack.length - 2];
          if (!dead && under && top!.pure && under.pure) {
            const zero = [under, top!].find((entry) => entry.value === 0);
            const one = [under, top!].find((entry) => entry.value === 1);
            const other = under === (zero ?? one) ? top! : under;
            if (op === Op.I32And && zero) {
              stack.length -= 2;
              out.at = under.at;
              push(out.at, 0);
              out.byte(Op.I32Const);
              out.byte(0);
              continue;
            }
            if (op === Op.I32And ? one && other.condition : zero) {
              const size = (other === top ? out.at : top!.at) - other.at;
              out.bytes.copyWithin(under.at, other.at, other.at + size);
              out.at = under.at + size;
              stack.length -= 2;
              stack.push({ ...other, at: under.at });
              continue;
            }
          }
          combine(2, !!top?.condition && !!stack[stack.length - 2]?.condition);
          break;
        }
        case 0x25: // Table elements.
        case 0x26:
        case 0x3f: // Memory size and growth.
        case 0x40:
          reader.skipNumber();
          stack = [];
          break;
        case 0xfc: {
          const which = reader.unsigned();
          // Saturating conversions have no operands.
          if (which >= 8) {
            reader.skipNumber();
            if (which !== 9 && which !== 11 && which !== 13 && which < 15) {
              reader.skipNumber();
            }
          }
          stack = [];
          break;
        }
        case 0xfe: {
          // Linked C libraries can use Wasm atomics even in a single-threaded
          // engine. Preserve the operation and forget facts across the barrier.
          const which = reader.unsigned();
          if (which === 3) {
            reader.skipNumber(); // atomic.fence has one reserved zero byte.
          } else if (which <= 2 || (which >= 0x10 && which <= 0x4e)) {
            reader.memory();
          } else {
            throw Error(`unexpected atomic instruction ${which}`);
          }
          stack = [];
          break;
        }
        case 0xfd:
          throw Error(`this engine has an unexpected instruction ${op}`);
        default:
          if (op >= 0x28 && op <= 0x35) {
            const at = reader.memory() + (top?.value ?? 0);
            if (op === Op.I32Load8 && at >= ASK && at < ASK + 0x3000) {
              if (!dead) {
                if (top?.value === undefined || !top.pure) {
                  throw Error("a question of this engine is not where it should be");
                }
                out.at = top.at;
                const rule = [Rule.Values, Rule.Builtins, Rule.Methods][
                  (at - ASK) >> 12
                ];
                const asked = [fact(rule, (at - ASK) & 0xfff), ...(ANY[rule] ?? [])];
                top.value = holds(...asked) ? 1 : 0;
                out.byte(Op.I32Const);
                out.byte(top.value);
              }
              continue;
            }
            combine(1);
          } else if (op >= 0x36 && op <= 0x3e) {
            reader.memory();
            stack.length = Math.max(stack.length - 2, 0);
            changes();
          } else if (isUnary(op)) {
            combine(1);
          } else if (op !== 0x01) {
            // Comparisons, and all the operations with two operands.
            combine(2, op <= 0x66);
          }
      }
      if (dead) {
        continue;
      }
      out.copy(bytes, start, reader.at);
      dead = leaves;
    }
    return { body: out.done(), calls, makes, refused };
  }

  /** The module for a program that uses only this. */
  cutFor(uses: Uses) {
    const known = new Set<number>();
    [uses.operations, uses.builtins, uses.methods, uses.values].forEach((set, rule) =>
      set.forEach((number) => known.add(fact(rule, number)))
    );
    const kept = new Map<number, Kept>();
    // Functions named by data can be called whenever the data is read.
    const waiting = [...this.roots];
    for (const index of this.named) {
      known.add(address(index));
      waiting.push(index);
    }
    // The functions to look at again once one of these holds.
    const refused = new Map<number, Set<number>>();
    while (waiting.length) {
      const index = waiting.pop()!;
      if (index < this.imported || kept.has(index)) {
        continue;
      }
      const function_ = this.cut(this.bodies[index - this.imported], known);
      kept.set(index, function_);
      waiting.push(...function_.calls);
      for (const one of function_.refused) {
        const others = refused.get(one);
        if (others) {
          others.add(index);
        } else {
          refused.set(one, new Set([index]));
        }
      }
      for (const one of function_.makes) {
        if (!known.has(one)) {
          known.add(one);
          for (const other of refused.get(one) ?? []) {
            kept.delete(other);
            waiting.push(other);
          }
        }
      }
    }
    return { bytes: this.finish(kept), known, kept };
  }

  finish(kept: Map<number, Kept>) {
    this.check(kept);
    return this.write(kept);
  }

  /** No code that is left leads to a function that is not. */
  private check(kept: Map<number, Kept>) {
    const lost = (index: number) => index >= this.imported && !kept.has(index);
    const missing = [...this.roots, ...this.named].find(lost);
    if (missing !== undefined) {
      throw Error(`${this.name(missing)} would be missing in the engine`);
    }
    for (const [index, { calls }] of kept) {
      const called = calls.find(lost);
      if (called !== undefined) {
        throw Error(
          `${this.name(called)} would be missing in the engine, but ${this.name(index)} calls it`
        );
      }
    }
  }

  /** Data with the addresses of functions, which it returns, as the finished table has
   *  them. A block may lack the zeros it would begin or end with, also of an address. */
  private readData(from: number) {
    const named = new Set<number>();
    const words = [...this.addresses].filter((at) => at >= from);
    const found = segments(this.bytes, from).map((segment) => {
      const { start, end, address, head } = segment;
      const own = words.filter((at) => at >= start && at < end);
      // An address of which the data leaves out some bytes gets them back.
      const first = Math.min(start, ...own.map((at) => at - 2));
      const last = Math.max(end, ...own.map((at) => at + 2));
      if (address === undefined && last - first !== end - start) {
        throw Error("this engine's data ends inside an address");
      }
      const data = new Uint8Array(last - first);
      data.set(this.bytes.subarray(start, end), start - first);
      const view = new DataView(data.buffer);
      for (const at of own) {
        const index = wordAt(this.bytes, at, segment) - TABLE_BASE;
        named.add(this.elements[index]);
        view.setUint32(at - 2 - first, index + 1, true);
      }
      return address === undefined
        ? { head, at: -1, data }
        : { head: Uint8Array.of(0), at: address - start + first, data };
    });
    return { segments: found, named };
  }

  write(kept: Map<number, Kept>) {
    const out = new Writer(this.bytes.length);
    out.copy(this.bytes, 0, 8);
    for (const { id, start, end } of this.sections) {
      let content = this.bytes.subarray(start, end);
      if (id === 4) {
        // The table: its element type, flags and first size.
        const reader = new Reader(this.bytes, start + 3);
        const size = reader.unsigned();
        const table = new Writer(end - start + 8);
        table.copy(this.bytes, start, start + 3);
        table.unsigned(size - TABLE_BASE + 1);
        table.copy(this.bytes, reader.at, end);
        content = table.done();
      } else if (id === 9) {
        const elements = new Writer(end - start);
        elements.copy(Uint8Array.of(1, 0, Op.I32Const, 1, Op.End));
        elements.unsigned(this.elements.length);
        this.elements.forEach((index) => elements.unsigned(index));
        content = elements.done();
      } else if (id === 10) {
        const code = new Writer(end - start);
        code.unsigned(this.bodies.length);
        this.bodies.forEach((_, i) => {
          const body = kept.get(i + this.imported)?.body;
          if (body) {
            code.unsigned(body.length);
            code.copy(body);
          } else {
            code.copy(Uint8Array.of(3, 0, Op.Unreachable, Op.End));
          }
        });
        content = code.done();
      } else if (id === 11) {
        const data = new Writer(end - start + 8 * this.addresses.size + 64);
        data.unsigned(this.segments.length);
        for (const segment of this.segments) {
          data.copy(segment.head);
          if (segment.at >= 0) {
            data.byte(Op.I32Const);
            data.signed(segment.at);
            data.byte(Op.End);
          }
          data.unsigned(segment.data.length);
          data.copy(segment.data);
        }
        content = data.done();
      } else if (id === 0) {
        continue;
      }
      out.byte(id);
      out.unsigned(content.length);
      out.copy(content);
    }
    // Should one of these be called after all, the trace of the error says which. See
    // src/platform/web/explained.ts. A profile needs the names of all.
    const lost = this.elements.filter((index) => !kept.has(index));
    const all = process.env.ZIRAN_WEB_NAMES ? [...kept.keys(), ...lost] : lost;
    const named = [...new Set(all)]
      .filter((index) => index >= this.imported)
      .sort((a, b) => a - b);
    const names = new Writer(32 * named.length);
    names.unsigned(named.length);
    for (const index of named) {
      const name = new TextEncoder().encode(
        (kept.has(index) ? "" : "without ") + this.name(index)
      );
      names.unsigned(index);
      names.unsigned(name.length);
      names.copy(name);
    }
    const list = names.done();
    const functions = new Writer(list.length + 8);
    functions.byte(1);
    functions.unsigned(list.length);
    functions.copy(list);
    out.section("name", functions.done());
    return out.done();
  }
}

/** The kinds of ZX_PART_... that a program itself decides. */
const Kind = { Power: 5, Live: 6, Realm: 7, Hosted: 8 };

/** The core operations that a METHOD_DEFINE of this function registers, or undefined if
 *  some are not written out in it. */
function registered(program: ZxProgram, code: number[][]): number[] | undefined {
  const methods: number[] = [];
  // Track the last definition once per function. Read arguments before
  // installing the result, since a call can overwrite its own input.
  const definitions = new Map<number, number[]>();
  const constant = (register: number) => {
    const [op, , low, high] = definitions.get(register) ?? [];
    if (op === OP.STRING) {
      return program.strings[low];
    }
    if (op === OP.NUMBER) {
      return new Float64Array(Uint32Array.of(low, high).buffer)[0];
    }
  };
  for (const instruction of code) {
    const [op, result, callee] = instruction;
    const target = op === OP.CALL ? definitions.get(callee) : undefined;
    if (target?.[0] !== OP.BUILTIN || target[2] !== VALUE_BUILTIN.METHOD_DEFINE) {
      definitions.set(result, instruction);
      continue;
    }
    for (let i = 3; i < instruction.length; i += 4) {
      const value = constant(instruction[i]);
      if (typeof value === "number") {
        methods.push(value);
      } else if (value !== undefined) {
        // Each name is followed by its number and its length, from 256 up.
        for (const [, core] of value.matchAll(/([\u0100-\uffff])[^]/g)) {
          methods.push(core.charCodeAt(0) - 256);
        }
      } else {
        return;
      }
    }
    definitions.set(result, instruction);
  }
  return methods;
}

/** What the engine needs for a program. HOSTED: its page also runs services in
 *  TypeScript. LIVE: its busy functions are translated while it runs. */
export function engineUses(
  program: ZxProgram | { methods: number[]; values: number[]; strings: string[] },
  bindings: { operations: Set<number>; builtins: Set<number> },
  { hosted, live }: { hosted: boolean; live: boolean }
): Uses {
  const values = new Set(hosted ? [Kind.Hosted] : []);
  if (program.strings.some((text) => text.includes("ShadowRealm"))) {
    values.add(Kind.Realm);
  }
  if (!("functions" in program)) {
    for (const kind of program.values) {
      if (live || kind !== Kind.Live) {
        values.add(kind);
      }
    }
    return { ...bindings, methods: new Set(program.methods), values };
  }
  let methods: Set<number> | undefined = new Set();
  for (const { code } of program.functions) {
    let defines = false;
    for (let at = 0; at < code.length; at++) {
      const [op, first, second] = code[at];
      if (op === OP.ARITH && second === 5) {
        values.add(Kind.Power);
      }
      // Without a loop, and without functions that others can call again and again,
      // nothing gets busy.
      const target = op === OP.JUMP ? first : op === OP.BRANCH ? second : Infinity;
      if (live && (op === OP.CLOSURE || target <= at)) {
        values.add(Kind.Live);
      }
      if (op === OP.BUILTIN && second === VALUE_BUILTIN.METHOD_DEFINE) {
        defines = true;
      }
    }
    if (defines && methods) {
      const some = registered(program, code);
      if (!some) {
        methods = undefined;
      } else {
        for (const method of some) {
          methods.add(method);
        }
      }
    }
  }
  // A view of numbers has the methods of a list under numbers of its own.
  methods?.forEach((core) => core >= 192 && core < 232 && methods!.add(core - 64));
  return { ...bindings, methods: methods ?? new Set(numbers), values };
}

/** An engine for any program. */
export function everything(): Uses {
  const all = new Set(numbers);
  return { operations: all, builtins: all, methods: all, values: all };
}

const numbers = Array.from({ length: 0xfff }, (_, i) => i);

/** Makes the engine in this folder the one for a program, or for any program. */
export function fitEngine(output: string, uses = everything()) {
  const file = path.join(output, "native-module.wasm");
  const bytes = fs.readFileSync(file);
  if (hasParts(bytes)) {
    fs.writeFileSync(file, fittedBytes(bytes, uses));
  }
}

// The cut depends only on the linked engine, its reachability rules and
// the four sets passed to cutFor. Different apps can need identical code.
// Keep 32 slots of at most 4 MiB each even for a long sweep of programs.
function fittedBytes(bytes: Buffer, uses: Uses) {
  const facts = [uses.operations, uses.builtins, uses.methods, uses.values].map((set) =>
    [...set].sort((a, b) => a - b)
  );
  const key = createHash("sha256")
    .update(fs.readFileSync(new URL(import.meta.url)))
    .update(JSON.stringify(facts))
    .update(bytes)
    .digest();
  const directory = path.join(
    process.env.XDG_CACHE_HOME || path.join(os.homedir(), ".cache"),
    "ziran/web-fitted"
  );
  const slot = path.join(directory, String(key[0] % 32));
  const max = 4 << 20;
  try {
    const saved = fs.readFileSync(slot);
    if (saved.length > 64 && saved.subarray(0, 32).equals(key)) {
      const body = saved.subarray(64);
      if (createHash("sha256").update(body).digest().equals(saved.subarray(32, 64))) {
        return body;
      }
    }
  } catch (error) {
    if ((error as NodeJS.ErrnoException).code !== "ENOENT") {
      throw error;
    }
  }
  const body = new Engine(bytes).cutFor(uses).bytes;
  if (body.length + 64 <= max) {
    fs.mkdirSync(directory, { recursive: true });
    const temporary = fs.mkdtempSync(path.join(directory, "fit-"));
    try {
      const pending = path.join(temporary, "module");
      const digest = createHash("sha256").update(body).digest();
      fs.writeFileSync(pending, Buffer.concat([key, digest, body]));
      fs.renameSync(pending, slot);
    } finally {
      fs.rmSync(temporary, { recursive: true, force: true });
    }
  }
  return body;
}

/** Whether an engine was compiled with ZX_PARTS. */
function hasParts(bytes: Uint8Array) {
  return Buffer.from(bytes.buffer, bytes.byteOffset, bytes.length).includes(
    "zx_part_missing"
  );
}
