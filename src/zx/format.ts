import { readGraph } from "./reader.ts";
import { schema } from "./opcodes.ts";

export { schema };

const imageMagic = new TextEncoder().encode("ZX02");
const imageVersion = 2;

function hasImageMagic(bytes: Uint8Array): boolean {
  return bytes.length >= 8 && imageMagic.every((byte, index) => bytes[index] === byte);
}

export function isGraph(bytes: Uint8Array): boolean {
  return (
    bytes.length >= 4 &&
    new DataView(bytes.buffer, bytes.byteOffset, 4).getUint32(0, true) === 0x3330585a
  );
}

export function isCurrentZxImage(bytes: Uint8Array): boolean {
  if (isGraph(bytes) && bytes.length >= 16) {
    const header = new DataView(bytes.buffer, bytes.byteOffset, 16);
    return (
      header.getUint32(4, true) === 3 &&
      header.getUint32(8, true) === bytes.length &&
      header.getUint32(12, true) === 0
    );
  }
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
  const names = new Set<string>();
  for (const fn of program.functions) {
    for (const op of fn.code) {
      if (op[0] === OP.SERVICE || op[0] === OP.VALUE_SERVICE) {
        names.add(program.strings[op[2]]);
      }
    }
  }
  return [...names].sort();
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
  return checkProgram(p);
}

function checkProgram(
  p: ZxProgram,
  bodies?: DataView[],
  bindings?: ZxBindings,
  verifiedGraph = false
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
  function checkOp(length: number, op: number, n: number, a: number, b: number) {
    const count = operandCounts[op];
    if (!count || (op === OP.DIRECT && !verifiedGraph)) {
      throw Error(`invalid instruction ${op}`);
    }
    if (count > 0 ? n !== count : n < -count) {
      throw Error("invalid operand count");
    }
    if (op === OP.OBJECT && !(n & 1)) {
      throw Error("invalid object");
    }
    if (op === OP.RESOURCE && b >= (p.resources?.length ?? 0)) {
      throw Error("invalid resource reference");
    }
    if (op === OP.SERVICE || op === OP.VALUE_SERVICE) {
      if (b >= p.strings.length || !/^[a-z][a-z0-9-]{0,62}$/.test(p.strings[b])) {
        throw Error("invalid service reference");
      }
      bindings?.services.add(p.strings[b]);
    } else if (op === OP.NATIVE) {
      if (b >= p.strings.length) {
        throw Error("invalid native reference");
      }
      bindings?.natives.add(p.strings[b]);
    }
    if ((op === OP.JUMP && a >= length) || (op === OP.BRANCH && b >= length)) {
      throw Error("invalid branch target");
    }
    if (
      op === OP.CLOSURE &&
      (b >= p.functions.length || n - 2 !== p.functions[b].captures)
    ) {
      throw Error("invalid closure");
    }
  }
  for (let i = 0; i < p.functions.length; i++) {
    const f = p.functions[i];
    const body = bodies?.[i];
    const length = body ? body.getUint32(0, true) : f.code.length;
    if (
      f.module >= p.modules.length ||
      f.locals < f.arity ||
      f.parameters.length !== f.arity ||
      !length
    ) {
      throw Error("invalid function");
    }
    if (body) {
      // The image reader checked record boundaries. Only these two operands
      // can reference another table or a branch destination during validation.
      let at = 4;
      for (let k = 0; k < length; k++) {
        const op = body.getUint32(at, true),
          n = body.getUint32(at + 4, true);
        checkOp(
          length,
          op,
          n,
          n ? body.getUint32(at + 8, true) : 0,
          n > 1 ? body.getUint32(at + 12, true) : 0
        );
        at += 8 + n * 4;
      }
      deferCode(f, body);
    } else {
      for (const op of f.code) {
        if (!op.every(uint)) {
          throw Error("invalid instruction");
        }
        checkOp(length, op[0], op.length - 1, op[1], op[2]);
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

// Only web packaging opts into the compact record forms. The canonical
// encoder keeps the exact fixed-width representation for portable artifacts.
const compactFlag = 0x80000000;

function varSize(n: number) {
  return n < 128 ? 1 : n < 16384 ? 2 : n < 2097152 ? 3 : n < 268435456 ? 4 : 5;
}

export function encode(p: ZxProgram, compact = false) {
  validate(p);
  // Header, table counts, root and entry slots. Count complete records first
  // so even a large linked app needs only one output buffer.
  let size = imageMagic.length + 8 * 4;
  const shortStrings = new Map<string, Uint8Array>();
  const utf8 = new TextEncoder();
  for (const text of p.strings) {
    // TextEncoder would replace unpaired UTF-16 surrogates. Keep their units.
    if (compact && text.length && !/[\ud800-\udfff]/u.test(text)) {
      const bytes = utf8.encode(text);
      if (bytes.length < text.length * 2) {
        shortStrings.set(text, bytes);
      }
    }
    size += 4 + (shortStrings.get(text)?.length ?? text.length * 2);
  }
  for (const m of p.modules) {
    size += 16 + m.exports.length * 16;
  }
  for (const f of p.functions) {
    size += 32 + f.parameters.length * 4;
    if (compact) {
      size += 4; // Total number of operands for one allocation on load.
    }
    for (const op of f.code) {
      if (compact) {
        size += varSize(op[0]);
        if (operandCounts[op[0]] < 0) {
          size += varSize(op.length - 1);
        }
        for (let i = 1; i < op.length; i++) {
          size += varSize(op[i]);
        }
      } else {
        size += (op.length + 1) * 4;
      }
    }
  }
  for (const resource of p.resources ?? []) {
    // validate() restricts MIME names to ASCII.
    size += 8 + resource.mime.length + resource.bytes.length;
  }
  const out = new Uint8Array(size);
  const view = new DataView(out.buffer);
  out.set(imageMagic);
  let at = imageMagic.length;
  const word = (n: number) => {
    view.setUint32(at, n, true);
    at += 4;
  };
  const variable = (n: number) => {
    while (n >= 128) {
      out[at++] = (n & 127) | 128;
      n >>>= 7;
    }
    out[at++] = n;
  };
  word(imageVersion);
  word(p.strings.length);
  for (const s of p.strings) {
    const bytes = shortStrings.get(s);
    if (bytes) {
      word(compactFlag | bytes.length);
      out.set(bytes, at);
      at += bytes.length;
      continue;
    }
    word(s.length);
    for (let i = 0; i < s.length; i++) {
      view.setUint16(at, s.charCodeAt(i), true);
      at += 2;
    }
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
    for (const n of [f.result, f.captures, f.locals, f.registers]) {
      word(n);
    }
    word(f.code.length | (compact ? compactFlag : 0));
    const totalAt = at;
    let total = 0;
    if (compact) {
      word(0);
    }
    const operand = compact ? variable : word;
    for (const op of f.code) {
      operand(op[0]);
      if (!compact || operandCounts[op[0]] < 0) {
        operand(op.length - 1);
      }
      total += op.length - 1;
      for (let i = 1; i < op.length; i++) {
        operand(op[i]);
      }
    }
    if (compact) {
      view.setUint32(totalAt, total, true);
    }
  }
  word(p.root);
  word(p.entry);
  word(p.view);
  word(p.resources?.length ?? 0);
  for (const resource of p.resources ?? []) {
    word(resource.mime.length);
    for (let i = 0; i < resource.mime.length; i++) {
      out[at++] = resource.mime.charCodeAt(i);
    }
    word(resource.bytes.length);
    out.set(resource.bytes, at);
    at += resource.bytes.length;
  }
  return out;
}

// Keep cold functions packed. On first use replace the accessor with the
// ordinary mutable instruction array, releasing that function's byte buffer.
function deferCode(fn: ZxFunction, body: DataView) {
  function set(code: number[][]) {
    Object.defineProperty(fn, "code", { value: code, writable: true });
  }
  Object.defineProperty(fn, "code", {
    set,
    get() {
      // Array.from creates own data properties even if a guest has installed
      // indexed accessors on Array.prototype. Avoid per-word descriptors.
      let at = 4;
      const code = Array.from({ length: body.getUint32(0, true) }, () => {
        const opcode = body.getUint32(at, true);
        const size = body.getUint32(at + 4, true);
        at += 8;
        const op = Array.from({ length: size + 1 }, (_, i) =>
          i ? body.getUint32(at + (i - 1) * 4, true) : opcode
        );
        at += size * 4;
        return op;
      });
      set(code);
      return code;
    }
  });
}

export function decode(
  buffer: ArrayBuffer | Uint8Array,
  bindings?: ZxBindings
): ZxProgram {
  const image = buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer);
  const bytes = isGraph(image) ? readGraph(image) : image;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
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
  const strings: string[] = [];
  // TextDecoder handles unaligned little-endian input. Preserve raw code units
  // whenever decoding may have substituted a lone surrogate with U+FFFD.
  const utf16 = new TextDecoder("utf-16le", { ignoreBOM: true });
  const textUtf8 = new TextDecoder("utf-8", { ignoreBOM: true });
  const units: number[] = [];
  for (let n = count(); n; n--) {
    const record = word();
    const size = record & ~compactFlag;
    if (record & compactFlag) {
      if (size > bytes.length - at) {
        throw Error("truncated string");
      }
      strings.push(textUtf8.decode(bytes.subarray(at, at + size)));
      at += size;
      continue;
    }
    if (size > (bytes.length - at) / 2) {
      throw Error("truncated string");
    }
    if (size >= 64) {
      const decoded = utf16.decode(bytes.subarray(at, at + size * 2));
      if (!decoded.includes("\ufffd")) {
        strings.push(decoded);
        at += size * 2;
        continue;
      }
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
  const variable = () => {
    let n = 0;
    for (let shift = 0; shift <= 28; shift += 7) {
      const b = bytes[at++];
      if (b === undefined || (shift === 28 && b > 15)) {
        throw Error("invalid ZX integer");
      }
      n |= (b & 127) << shift;
      if (b < 128) {
        return n >>> 0;
      }
    }
    throw Error("invalid ZX integer");
  };
  // Expand to the same lazy instruction storage used for ordinary images.
  const compactBody = (length: number) => {
    const total = count();
    if (length + total > bytes.length - at || total < length) {
      throw Error("invalid compact ZX function");
    }
    const body = new DataView(new ArrayBuffer(4 * (1 + 2 * length + total)));
    body.setUint32(0, length, true);
    let offset = 4,
      remaining = total;
    for (let i = 0; i < length; i++) {
      const op = variable(),
        arity = operandCounts[op];
      if (!arity) {
        throw Error("invalid instruction");
      }
      const size = arity > 0 ? arity : variable();
      if (size > remaining) {
        throw Error("invalid compact ZX operand count");
      }
      remaining -= size;
      body.setUint32(offset, op, true);
      body.setUint32(offset + 4, size, true);
      offset += 8;
      for (let j = 0; j < size; j++) {
        body.setUint32(offset, variable(), true);
        offset += 4;
      }
    }
    if (remaining) {
      throw Error("invalid compact ZX operand count");
    }
    return body;
  };
  const functions: ZxFunction[] = [],
    bodies: DataView[] = [];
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
    const start = at;
    const length = word();
    if (length & compactFlag) {
      bodies.push(compactBody(length & ~compactFlag));
      functions.push(f);
      continue;
    }
    if (length > (bytes.length - at) / 8) {
      throw Error("truncated ZX image");
    }
    for (let k = 0; k < length; k++) {
      word(); // opcode
      const size = count();
      if (size > (bytes.length - at) / 4) {
        throw Error("truncated ZX image");
      }
      at += size * 4;
    }
    // Do not retain the entire image or depend on the caller's mutable bytes.
    bodies.push(new DataView(Uint8Array.from(bytes.subarray(start, at)).buffer));
    functions.push(f);
  }
  const root = word(),
    entry = word() | 0,
    viewSlot = word() | 0;
  const resources: NonNullable<ZxProgram["resources"]> = [];
  const utf8 = new TextDecoder("utf-8", { fatal: true });
  for (let n = count(); n; n--) {
    const size = count(),
      mime = utf8.decode(bytes.subarray(at, at + size));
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
    bodies,
    bindings,
    isGraph(image)
  );
}
