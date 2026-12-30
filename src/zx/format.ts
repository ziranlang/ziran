import { readGraph, readWebGraph, type NumericCore } from "./reader.ts";
import { schema } from "./opcodes.ts";

export { schema };

export function isCurrentZxImage(bytes: Uint8Array): boolean {
  if (bytes.length < 16) {
    return false;
  }
  const header = new DataView(bytes.buffer, bytes.byteOffset, 16);
  const revision = header.getUint32(4, true);
  return (
    header.getUint32(0, true) === 0x3130585a &&
    (revision === 1 || revision === 2) &&
    header.getUint32(8, true) === bytes.length &&
    // ZX01_FEATURES requires compact instructions, block prefixes and text.
    // An image can also have parents, bit 4, and a table of source lines, bit 5.
    (header.getUint32(12, true) & ~48) === 7
  );
}

export interface ZxExport {
  name: number;
  slot: number;
  type: number;
}

export interface ZxModule {
  id: number;
  source?: number; // The text that names its file.
  init: number;
  slots: number;
  types?: number[]; // Wire type of each slot; absent when every slot is dyn.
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
  lines?: Uint32Array; // The source line of each instruction, 0 if unknown.
}

// The function that makes the parent of one kind of value, the kind where a
// search goes on after it, and the texts of its keys.
export interface ZxParent {
  kind: number;
  initializer: number;
  base: number;
  names: string[];
}

export const ASYNC_RESULT = 253;

export interface ZxProgram {
  resources?: { mime: string; bytes: Uint8Array }[];
  strings: string[];
  modules: ZxModule[];
  functions: ZxFunction[];
  parents?: ZxParent[];
  root: number;
  entry: number;
  view: number;
  // Present on decoded images: the reader's numeric core for script runtimes.
  numeric?: NumericCore;
}

export const OP = Object.fromEntries(schema.map(([name, id]) => [name, id]));

export interface ZxExports {
  view: number;
  root: number;
  strings: string[];
  modules: { exports: { name: number }[] }[];
}

export function hasMountedService(program: ZxExports): boolean {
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

export interface ZxBindings {
  natives: Set<string>;
  services: Set<string>;
  operations?: Set<number>;
  builtins?: Set<number>;
  memory?: Set<number>;
  library?: boolean;
}

// Preserve lone UTF-16 surrogates and BOMs exactly as the native reader does.
function text(units: Uint16Array) {
  let value = "";
  for (let i = 0; i < units.length; i += 4096) {
    value += String.fromCharCode(...units.subarray(i, i + 4096));
  }
  return value;
}

// Cold functions keep compact instructions. Copy only their code out of the
// temporary reader instance so a single cold body cannot retain its heap.
function unpackOnDemand(
  fields: Omit<ZxFunction, "code">,
  length: number,
  packed: Uint32Array
): ZxFunction {
  let compact: Uint32Array | null = packed;
  let body: number[][] = [];
  return {
    ...fields,
    get code() {
      if (compact) {
        const words = compact;
        let at = 0;
        body = Array.from({ length }, () => {
          const start = at + 1;
          at = start + words[at];
          return Array.from(words.subarray(start, at));
        });
        compact = null;
      }
      return body;
    },
    set code(value) {
      compact = null;
      body = value;
    }
  };
}

export function decode(
  buffer: ArrayBuffer | Uint8Array,
  bindings?: ZxBindings
): ZxProgram {
  const image = buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer);
  return decodeGraph(readGraph(image), bindings);
}

export async function decodeWeb(image: Uint8Array, bindings?: ZxBindings) {
  return decodeGraph(await readWebGraph(image), bindings);
}

function decodeGraph(
  graph: ReturnType<typeof readGraph>,
  bindings?: ZxBindings
): ZxProgram {
  // tools/web/reader.c constructs this private view only after the shared
  // verifier has checked the graph, imports, branch targets and operands.
  const { memory, start, numeric } = graph;
  const words = new Uint32Array(memory);
  const bytes = new Uint8Array(memory);
  let at = start / 4;
  const word = () => words[at++];
  const slotTypes = (slots: number, types: number) => ({
    slots,
    ...(types && { types: Array.from(bytes.subarray(types, types + slots)) })
  });
  const root = word(),
    entry = word() | 0,
    view = word() | 0;
  const stringCount = word(),
    moduleCount = word(),
    functionCount = word(),
    resourceCount = word();
  const strings = Array.from({ length: stringCount }, () =>
    text(new Uint16Array(memory, word(), word()))
  );
  const modules = Array.from({ length: moduleCount }, () => ({
    id: word(),
    source: word(),
    init: word(),
    ...slotTypes(word(), word()),
    exports: Array.from({ length: word() }, () => ({
      name: word(),
      slot: word(),
      type: word()
    }))
  }));
  const functions = Array.from({ length: functionCount }, () => {
    const name = word(),
      module = word(),
      arity = word(),
      parameters = word();
    const fields = {
      name,
      module,
      arity,
      parameters: Array.from(bytes.subarray(parameters, parameters + arity)),
      result: word(),
      captures: word(),
      locals: word(),
      registers: word()
    };
    const length = word(),
      first = word() / 4,
      lines = word() / 4;
    let size = 2 * length;
    for (let i = 0; i < length; i++) {
      size += words[first + 3 * i + 1];
    }
    const code = new Uint32Array(size);
    let dst = 0;
    for (let i = 0; i < length; i++) {
      const pc = first + i * 3;
      const op = words[pc],
        n = words[pc + 1],
        args = words[pc + 2] / 4;
      code[dst++] = n + 1;
      code[dst++] = op;
      for (let j = 0; j < n; j++) {
        code[dst++] = words[args + j];
      }
      bindings?.operations?.add(op);
      const name = op === OP.NATIVE ? strings[words[args + 1]] : "";
      // html.document(true) only asks whether the program shows a page. Every engine
      // knows that, so the program needs no document for it.
      const next = words[pc + 5] / 4;
      const asks =
        name === "html.document" &&
        i + 1 < length &&
        words[pc + 3] === OP.CALL &&
        words[pc + 4] === 3 &&
        words[next + 1] === words[args];
      if (asks) {
        // Nothing to provide.
      } else if (bindings && op === OP.NATIVE) {
        bindings.natives.add(strings[words[args + 1]]);
      } else if (op === OP.BUILTIN) {
        bindings?.builtins?.add(words[args + 1]);
      } else if (op === OP.TYPED_MEMORY) {
        bindings?.memory?.add(words[args + 1]);
      } else if (op === OP.SERVICE || op === OP.VALUE_SERVICE) {
        const name = strings[words[args + 1]];
        if (!/^[a-z][a-z0-9-]{0,62}$/.test(name)) {
          throw Error("invalid service reference");
        }
        bindings?.services.add(name);
      }
    }
    return unpackOnDemand(
      lines ? { ...fields, lines: words.slice(lines, lines + length) } : fields,
      length,
      code
    );
  });
  const decoder = new TextDecoder();
  const resources = Array.from({ length: resourceCount }, () => {
    const mime = word(),
      size = word(),
      data = word(),
      length = word();
    return {
      mime: decoder.decode(bytes.subarray(mime, mime + size)),
      bytes: bytes.slice(data, data + length)
    };
  });
  const parents = Array.from({ length: word() }, () => ({
    kind: word(),
    initializer: word(),
    base: word(),
    names: Array.from({ length: word() }, () => strings[word()])
  }));
  if (bindings) {
    bindings.library = Boolean(word());
  }
  return {
    strings,
    modules,
    functions,
    ...(parents.length && { parents }),
    resources,
    root,
    entry,
    view,
    numeric
  };
}
