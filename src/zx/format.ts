import { schema } from "./opcodes.ts";

export { schema };

const imageMagic = new TextEncoder().encode("ZX02");
const imageVersion = 2;

function hasImageMagic(bytes: Uint8Array): boolean {
  return bytes.length >= 8 && imageMagic.every((byte, index) => bytes[index] === byte);
}

export function isCurrentZxImage(bytes: Uint8Array): boolean {
  return (
    hasImageMagic(bytes) &&
    new DataView(bytes.buffer, bytes.byteOffset, 8).getUint32(4, true) === imageVersion
  );
}

export interface ZxExport {
  name: number;
  slot: number;
  signature: number;
  type: number;
}

export interface ZxModule {
  id: number;
  init: number;
  slots: number;
  exports: ZxExport[];
}

export interface ZxFunction {
  name: number;
  module: number;
  arity: number;
  parameters: number[];
  result: number;
  captures: number;
  locals: number;
  registers: number;
  code: number[][];
}

export const ASYNC_RESULT = 253;

export interface ZxProgram {
  resources?: { mime: string; bytes: Uint8Array }[];
  strings: string[];
  modules: ZxModule[];
  functions: ZxFunction[];
  root: number;
  entry: number;
  view: number;
}

export const OP = Object.fromEntries(schema.map(([name, id]) => [name, id]));

export function hasMountedService(program: ZxProgram): boolean {
  const root = program.modules[program.root];
  return (
    program.view >= 0 &&
    root.exports.some((item) =>
      /^[A-Z][A-Za-z0-9]*Service$/.test(program.strings[item.name])
    )
  );
}

export function serviceNames(program: ZxProgram): string[] {
  return [
    ...new Set(
      program.functions.flatMap((f) =>
        f.code
          .filter((op) => op[0] === OP.SERVICE || op[0] === OP.VALUE_SERVICE)
          .map((op) => program.strings[op[2]])
      )
    )
  ].sort();
}

const operandCounts: number[] = [];
for (const [, id, count] of schema) {
  operandCounts[id] = count;
}

export interface ZxBindings {
  natives: Set<string>;
  services: Set<string>;
}

export function validate(p: ZxProgram): ZxProgram {
  return checkProgram(p, false);
}

function checkProgram(
  p: ZxProgram,
  decoded: boolean,
  bindings?: ZxBindings
): ZxProgram {
  const uint = (x) => Number.isInteger(x) && x >= 0 && x <= 0xffffffff;
  for (const resource of p.resources ?? []) {
    if (
      typeof resource.mime !== "string" ||
      !/^[a-z0-9.+-]+\/[a-z0-9.+-]+$/.test(resource.mime) ||
      !(resource.bytes instanceof Uint8Array)
    ) {
      throw Error("invalid binary resource");
    }
  }
  if (!p.modules.length || !uint(p.root) || p.root >= p.modules.length) {
    throw Error("invalid root module");
  }
  for (const m of p.modules) {
    if (m.init >= p.functions.length || m.id >= p.strings.length) {
      throw Error("invalid module");
    }
    for (const e of m.exports) {
      if (
        e.slot >= m.slots ||
        e.name >= p.strings.length ||
        e.signature >= p.strings.length
      ) {
        throw Error("invalid export");
      }
    }
  }
  for (const f of p.functions) {
    if (
      f.module >= p.modules.length ||
      f.locals < f.arity ||
      f.parameters.length !== f.arity ||
      !f.code.length
    ) {
      throw Error("invalid function");
    }
    for (const op of f.code) {
      const count = operandCounts[op[0]];
      // All serialized operands have already passed through getUint32.
      if (!count || (!decoded && !op.every(uint))) {
        throw Error("invalid instruction");
      }
      const n = op.length - 1;
      if (count > 0 ? n !== count : n < -count) {
        throw Error("invalid operand count");
      }
      if (op[0] === OP.OBJECT && !(n & 1)) {
        throw Error("invalid object");
      }
      if (op[0] === OP.RESOURCE && op[2] >= (p.resources?.length ?? 0)) {
        throw Error("invalid resource reference");
      }
      if (op[0] === OP.SERVICE || op[0] === OP.VALUE_SERVICE) {
        if (
          op[2] >= p.strings.length ||
          !/^[a-z][a-z0-9-]{0,62}$/.test(p.strings[op[2]])
        ) {
          throw Error("invalid service reference");
        }
        bindings?.services.add(p.strings[op[2]]);
      } else if (op[0] === OP.NATIVE) {
        if (op[2] >= p.strings.length) {
          throw Error("invalid native reference");
        }
        bindings?.natives.add(p.strings[op[2]]);
      }
      if (
        (op[0] === OP.JUMP && op[1] >= f.code.length) ||
        (op[0] === OP.BRANCH && op[2] >= f.code.length)
      ) {
        throw Error("invalid branch target");
      }
      if (
        op[0] === OP.CLOSURE &&
        (op[2] >= p.functions.length || n - 2 !== p.functions[op[2]].captures)
      ) {
        throw Error("invalid closure");
      }
    }
  }
  for (const slot of [p.entry, p.view]) {
    if (!Number.isInteger(slot) || slot < -1 || slot >= p.modules[p.root].slots) {
      throw Error("invalid entry");
    }
  }
  return p;
}

export function encode(p: ZxProgram) {
  validate(p);
  const chunks: Uint8Array[] = [imageMagic];
  const word = (n) => {
    const b = new Uint8Array(4);
    new DataView(b.buffer).setUint32(0, n >>> 0, true);
    chunks.push(b);
  };
  word(imageVersion);
  word(p.strings.length);
  for (const s of p.strings) {
    const b = new Uint8Array(s.length * 2),
      view = new DataView(b.buffer);
    for (let i = 0; i < s.length; i++) {
      view.setUint16(i * 2, s.charCodeAt(i), true);
    }
    word(b.length / 2);
    chunks.push(b);
  }
  word(p.modules.length);
  for (const m of p.modules) {
    for (const n of [m.id, m.init, m.slots, m.exports.length]) {
      word(n);
    }
    for (const e of m.exports) {
      for (const n of [e.name, e.slot, e.signature, e.type]) {
        word(n);
      }
    }
  }
  word(p.functions.length);
  for (const f of p.functions) {
    word(f.name);
    word(f.module);
    word(f.arity);
    for (const n of f.parameters) {
      word(n);
    }
    for (const n of [f.result, f.captures, f.locals, f.registers, f.code.length]) {
      word(n);
    }
    for (const op of f.code) {
      word(op[0]);
      word(op.length - 1);
      for (const n of op.slice(1)) {
        word(n);
      }
    }
  }
  word(p.root);
  word(p.entry);
  word(p.view);
  word(p.resources?.length ?? 0);
  for (const resource of p.resources ?? []) {
    const mime = new TextEncoder().encode(resource.mime);
    word(mime.length);
    chunks.push(mime);
    word(resource.bytes.length);
    chunks.push(resource.bytes);
  }
  const out = new Uint8Array(chunks.reduce((size, chunk) => size + chunk.length, 0));
  let offset = 0;
  for (const chunk of chunks) {
    out.set(chunk, offset);
    offset += chunk.length;
  }
  return out;
}

export function decode(
  buffer: ArrayBuffer | Uint8Array,
  bindings?: ZxBindings
): ZxProgram {
  const bytes = buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer),
    view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  let at = 0;
  const word = () => {
    if (at + 4 > bytes.length) {
      throw Error("truncated ZX image");
    }
    const n = view.getUint32(at, true);
    at += 4;
    return n;
  };
  const count = () => {
    const n = word();
    if (n > bytes.length - at) {
      throw Error("invalid ZX count");
    }
    return n;
  };
  if (!hasImageMagic(bytes)) {
    throw Error("not a current ZX image");
  }
  at = 4;
  if (word() !== imageVersion) {
    throw Error("unsupported ZX version");
  }
  const strings = [];
  // Bounded batches preserve every UTF-16 code unit, including lone surrogates.
  // DataView also handles unaligned slices and big-endian hosts.
  const units: number[] = [];
  for (let n = count(); n; n--) {
    const size = count();
    if (size > (bytes.length - at) / 2) {
      throw Error("truncated string");
    }
    let text = "";
    for (let left = size; left > 0; left -= units.length) {
      units.length = Math.min(left, 4096);
      for (let i = 0; i < units.length; i++) {
        units[i] = view.getUint16(at, true);
        at += 2;
      }
      text += String.fromCharCode(...units);
    }
    strings.push(text);
  }
  const modules = [];
  for (let n = count(); n; n--) {
    const m = { id: word(), init: word(), slots: word(), exports: [] };
    for (let k = count(); k; k--) {
      m.exports.push({
        name: word(),
        slot: word(),
        signature: word(),
        type: word()
      });
    }
    modules.push(m);
  }
  const functions = [];
  for (let n = count(); n; n--) {
    const f: ZxFunction = {
      name: word(),
      module: word(),
      arity: count(),
      parameters: [],
      result: 0,
      captures: 0,
      locals: 0,
      registers: 0,
      code: []
    };
    for (let k = f.arity; k; k--) {
      f.parameters.push(word());
    }
    f.result = word();
    // Frame sizes need not fit in the remaining serialized metadata.
    f.captures = word();
    f.locals = word();
    f.registers = word();
    f.code = [];
    for (let k = count(); k; k--) {
      const op = [word()];
      for (let size = count(); size; size--) {
        op.push(word());
      }
      f.code.push(op);
    }
    functions.push(f);
  }
  const root = word(),
    entry = word() | 0,
    viewSlot = word() | 0;
  const resources: NonNullable<ZxProgram["resources"]> = [];
  for (let n = count(); n; n--) {
    const size = count(),
      mime = new TextDecoder("utf-8", { fatal: true }).decode(
        bytes.subarray(at, at + size)
      );
    at += size;
    const length = count();
    resources.push({ mime, bytes: Uint8Array.from(bytes.subarray(at, at + length)) });
    at += length;
  }
  if (at !== bytes.length) {
    throw Error("trailing ZX data");
  }
  return checkProgram(
    {
      strings,
      modules,
      functions,
      resources,
      root,
      entry,
      view: viewSlot
    },
    true,
    bindings
  );
}
