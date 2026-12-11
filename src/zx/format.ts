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

export const schema: [string, number, number][] = [
  ["UNDEFINED", 1, 1],
  ["NUMBER", 2, 3],
  ["BOOLEAN", 3, 2],
  ["STRING", 4, 2],
  ["NULL", 5, 1],
  ["MOVE", 6, 2],
  ["LOCAL_GET", 7, 2],
  ["LOCAL_SET", 8, 2],
  ["GLOBAL_GET", 9, 3],
  ["GLOBAL_SET", 10, 3],
  ["CAPTURE_GET", 11, 2],
  ["CAPTURE_SET", 12, 2],
  ["BINARY", 13, 4],
  ["UNARY", 14, 3],
  ["JUMP", 15, 1],
  ["BRANCH", 16, 2],
  ["CALL", 17, -1],
  ["RETURN", 18, 1],
  ["CLOSURE", 19, -1],
  ["ARRAY", 20, -1],
  ["OBJECT", 21, -1],
  ["GET", 22, 3],
  ["SET", 23, 3],
  ["BUILTIN", 24, 2],
  ["METHOD", 25, -1],
  ["CELL_LOCAL", 26, 2],
  ["CELL_CAPTURE", 27, 2],
  ["LOCAL_NEW", 28, 2],
  ["RESOURCE", 29, 2],
  ["SERVICE", 30, 2],
  ["NATIVE", 31, 2],
  ["LUA_INDEX", 32, 4],
  ["LUA_SET_INDEX", 33, 3],
  ["LUA_ARITH", 34, 6],
  ["LUA_UNARY", 35, 3],
  ["LUA_COMPARE", 36, 4],
  ["LUA_TEST", 37, 2],
  ["LUA_CALL", 38, -1],
  ["LUA_METHOD", 39, -1],
  ["LUA_TABLE", 40, -1],
  ["LUA_VALUES", 41, -1],
  ["LUA_SELECT", 42, 3],
  ["ARGUMENT", 43, 2],
  ["VARARGS", 44, 2],
  ["LUA_CONCAT", 45, -1],
  ["LUA_FOR_NUMBER", 46, 3],
  ["LUA_STRING", 47, 2],
  ["LINE", 48, 1],
  ["CLEAR", 50, 2],
  ["LUA_TAILCALL", 49, -1],
  ["LUA_DEBUG_INFO", 51, -1],
  ["LUA_DEBUG_SCOPE", 52, -1],
  ["VALUE_SERVICE", 64, 2],
  ["THROW", 65, 1],
  ["TRY", 66, 4],
  ["AWAIT", 67, 2],
  ["SPREAD_ARRAY", 70, -1],
  ["SPREAD_OBJECT", 71, -1],
  ["CALL_SPREAD", 72, -1],
  ["METHOD_SPREAD", 73, -1]
];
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

const byId = new Map(schema.map((x) => [x[1], x]));

export function validate(p: ZxProgram): ZxProgram {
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
      const spec = byId.get(op[0]);
      if (!spec || !op.every(uint)) {
        throw Error("invalid instruction");
      }
      const n = op.length - 1;
      if (spec[2] >= 0 && n !== spec[2]) {
        throw Error("invalid operand count");
      }
      if (
        spec[2] < 0 &&
        n <
          (op[0] === OP.ARRAY || op[0] === OP.OBJECT
            ? 1
            : op[0] === OP.METHOD ||
                op[0] === OP.LUA_CALL ||
                op[0] === OP.LUA_TAILCALL ||
                op[0] === OP.LUA_TABLE
              ? 3
              : op[0] === OP.LUA_METHOD
                ? 4
                : op[0] === OP.SPREAD_ARRAY
                  ? 3
                  : op[0] === OP.SPREAD_OBJECT || op[0] === OP.CALL_SPREAD
                    ? 4
                    : op[0] === OP.METHOD_SPREAD
                      ? 5
                      : 2)
      ) {
        throw Error("invalid operands");
      }
      if (op[0] === OP.OBJECT && !(n & 1)) {
        throw Error("invalid object");
      }
      if (op[0] === OP.RESOURCE && op[2] >= (p.resources?.length ?? 0)) {
        throw Error("invalid resource reference");
      }
      if (
        (op[0] === OP.SERVICE || op[0] === OP.VALUE_SERVICE) &&
        (op[2] >= p.strings.length || !/^[a-z][a-z0-9-]{0,62}$/.test(p.strings[op[2]]))
      ) {
        throw Error("invalid service reference");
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

export function decode(buffer: ArrayBuffer | Uint8Array): ZxProgram {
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
  for (let n = count(); n; n--) {
    const size = count();
    if (size > (bytes.length - at) / 2) {
      throw Error("truncated string");
    }
    let text = "";
    for (let i = 0; i < size; i++) {
      text += String.fromCharCode(view.getUint16(at, true));
      at += 2;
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
  return validate({
    strings,
    modules,
    functions,
    resources,
    root,
    entry,
    view: viewSlot
  });
}
