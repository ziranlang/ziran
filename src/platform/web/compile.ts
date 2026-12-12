import { ASYNC_RESULT, OP, type ZxFunction, type ZxProgram } from "../../zx/format.ts";

// Turn the branches of a reducible ZX function into structured JavaScript. Each
// backward edge continues a loop. Each forward edge breaks a block ending at
// its destination, opened in the innermost loop containing that destination.
function blocks(code: number[][]) {
  const loops = new Map<number, number>();
  const firstJump = new Map<number, number>();
  for (const [pc, [op, a, b]] of code.entries()) {
    if (op !== OP.JUMP && op !== OP.BRANCH) {
      continue;
    }
    const target = op === OP.JUMP ? a : b;
    if (target <= pc) {
      loops.set(target, pc + 1);
    } else if (!firstJump.has(target)) {
      firstJump.set(target, pc);
    }
  }
  if (loops.size + firstJump.size > 128) {
    return;
  }
  const root = { start: 0, end: code.length, labels: [] as number[] };
  const regions = [root];
  const before = Array<string>(code.length + 1).fill("");
  const stack = [root];
  for (let pc = 0; pc <= code.length; pc++) {
    while (stack.length > 1 && stack.at(-1).end === pc) {
      stack.pop();
      before[pc] += "break;}\n";
    }
    const parent = stack.at(-1);
    const from = firstJump.get(pc);
    if (from !== undefined) {
      // An edge entering the middle of a loop cannot be a structured break.
      if (from < parent.start) {
        return;
      }
      parent.labels.push(pc);
      before[pc] += "}\n";
    }
    const end = loops.get(pc);
    if (end !== undefined) {
      if (end > parent.end) {
        return;
      }
      const loop = { start: pc, end, labels: [] };
      regions.push(loop);
      stack.push(loop);
    }
  }
  for (const region of regions.reverse()) {
    const { start, labels } = region;
    const header = region === root ? "" : `loop${start}:while(true){\n`;
    const breaks = labels
      .reverse()
      .map((pc) => `to${pc}:{\n`)
      .join("");
    // At zero the outer forward blocks enclose even a loop starting at zero.
    before[start] =
      region === root ? breaks + before[start] : before[start] + header + breaks;
  }
  return { before, targets: new Set([...loops.keys(), ...firstJump.keys()]) };
}

const imul = 77; // ZX_BUILTIN_IMUL
const isWord = (n: number) => Number.isInteger(n) && n >= 0 && n <= 0xffffffff;
const operators = [
  "+",
  "-",
  "*",
  "/",
  "%",
  "**",
  "===",
  "!==",
  "<",
  "<=",
  ">",
  ">=",
  "&",
  "|",
  "^",
  "<<",
  ">>",
  ">>>"
];
const names = (prefix: string, count: number, start = 0) =>
  Array.from({ length: count - start }, (_, i) => prefix + (i + start));

// Only numeric operands from decoded ZX records enter the generated source.
// Program strings (including property keys and function names) stay in the VM.
// Functions with suspension, captured cells, or unsupported control flow retain
// their normal execution frames. There is no speculative execution or replay.
function emit(program: ZxProgram, fn: ZxFunction, id: number) {
  // Bound the number of JS locals, nested labels and expanded assignments.
  // A Runtime can also be constructed directly from an in-memory program.
  if (
    fn.captures ||
    fn.result === ASYNC_RESULT ||
    !isWord(fn.arity) ||
    !isWord(fn.locals) ||
    !isWord(fn.registers) ||
    fn.parameters.length !== fn.arity ||
    !fn.parameters.every(isWord) ||
    fn.arity > 64 ||
    fn.locals + fn.registers > 512
  ) {
    return;
  }
  const code = fn.code;
  if (
    code.length > 2048 ||
    !code.some(([op]) => op === OP.BINARY) ||
    code.some((op) => op.length > 256 || !op.every(isWord))
  ) {
    return;
  }
  const flow = blocks(code);
  if (!flow) {
    return;
  }
  const out: string[] = [];
  const bits = new DataView(new ArrayBuffer(8));
  let valid = true;
  // A read of a known field on a fresh record needs only the captured
  // scalar. All other reads escape the record, so keep its original allocation.
  // This also covers C pointer temporaries made by an array subscript.
  const fresh = new Map<number, Map<string, string>>();
  const keys = new Map<number, string>();
  const constants = new Map<number, string>();
  const mutable = new Set(
    code.filter(([op]) => op === OP.LOCAL_SET || op === OP.LOCAL_NEW).map(([, i]) => i)
  );
  const reads = code.map(() => 0n),
    writes = code.map(() => 0n);
  const removable: Assignment[] = [];
  let pc = 0;
  const register = (i: number, write = false) => {
    if (i >= fn.registers) {
      valid = false;
    } else if (write) {
      writes[pc] |= 1n << BigInt(i);
    } else {
      reads[pc] |= 1n << BigInt(i);
    }
    fresh.delete(i);
    return `r${i}`;
  };
  const reg = (i: number) => constants.get(i) ?? register(i);
  const dest = (i: number, pure = false) => {
    keys.delete(i);
    constants.delete(i);
    if (pure && i < fn.registers) {
      removable.push({ pc, line: out.length, bit: 1n << BigInt(i) });
    }
    return register(i, true);
  };
  const inBounds = (obj: string, key: string) =>
    `Array.isArray(${obj}) && (${key}>>>0)===${key} && ${key}<${obj}.length`;
  const globalSlot = (m: number, slot: number) => {
    if (!program.modules[m] || slot >= program.modules[m].slots) {
      valid = false;
    }
    return `globals[${m}][${slot}]`;
  };
  const params = names("l", fn.arity);
  const variables = [...names("l", fn.locals, fn.arity), ...names("r", fn.registers)];
  out.push(
    `compiled[${id}]=()=>function zx${id}(${params}){`,
    `if(vm.depth===512)throw Error("function call depth exceeded");`,
    `if(arguments.length<${fn.arity})missing(${id},arguments.length);`
  );
  fn.parameters.forEach((type, i) => {
    if (type === 255) {
      return;
    }
    const mismatch =
      type === 1 ? `typeof l${i}!=="number"` : `valueType(l${i})!==${type}`;
    out.push(`if(${mismatch})throw Error("function argument type mismatch");`);
  });
  out.push(`vm.depth++;try{`, `let callee,${variables};`);
  // Facts are local to a straight-line run of instructions. Rejoin with no
  // assumptions, including at the first instruction of every loop.
  const kinds = new Map<number, string>();
  let expanded = 0;
  for (pc = 0; pc < code.length; pc++) {
    const instruction = code[pc];
    const [op, a, b, c, d] = instruction;
    if (flow.targets.has(pc)) {
      kinds.clear();
      fresh.clear();
      keys.clear();
      constants.clear();
    }
    if (flow.before[pc]) {
      out.push(flow.before[pc]);
    }
    expanded += op === OP.CLEAR ? b : instruction.length;
    if (expanded > 16384) {
      return;
    }
    let expression: string;
    let record: Map<string, string> | undefined;
    let kind = "";
    switch (op) {
      case OP.LINE:
        continue;
      case OP.CLEAR:
        if (a + b > fn.registers) {
          return;
        }
        for (let i = a; i < a + b; i++) {
          out.push(`${dest(i, true)}=undefined;`);
          kinds.delete(i);
        }
        continue;
      case OP.UNDEFINED:
        expression = "undefined";
        break;
      case OP.NULL:
        expression = "null";
        break;
      case OP.BOOLEAN:
        expression = String(!!b);
        break;
      case OP.NUMBER: {
        bits.setUint32(0, b, true);
        bits.setUint32(4, c, true);
        const value = bits.getFloat64(0, true);
        expression = `(${Object.is(value, -0) ? "-0" : String(value)})`;
        kind = "number";
        break;
      }
      case OP.STRING:
        if (b >= program.strings.length) {
          return;
        }
        expression = `strings[${b}]`;
        kind = "string";
        break;
      case OP.MOVE:
        expression = reg(b);
        kind = kinds.get(b);
        break;
      case OP.LOCAL_GET:
        if (b >= fn.locals) {
          return;
        }
        expression = `l${b}`;
        if (!mutable.has(b) && fn.parameters[b] === 1) {
          kind = "number";
        }
        break;
      case OP.LOCAL_SET:
      case OP.LOCAL_NEW:
        if (a >= fn.locals) {
          return;
        }
        out.push(`l${a}=${reg(b)};`);
        continue;
      case OP.GLOBAL_GET:
        expression = globalSlot(b, c);
        break;
      case OP.GLOBAL_SET:
        out.push(`${globalSlot(a, b)}=${reg(c)};`);
        continue;
      case OP.JUMP:
      case OP.BRANCH: {
        fresh.clear();
        const target = op === OP.JUMP ? a : b;
        const condition = op === OP.JUMP ? "" : `if(!${reg(a)})`;
        out.push(
          condition + (target <= pc ? `continue loop${target};` : `break to${target};`)
        );
        continue;
      }
      case OP.RETURN:
        out.push(`return ${reg(a)};`);
        continue;
      case OP.THROW:
        out.push(`throw ${reg(a)};`);
        continue;
      case OP.BINARY: {
        if (b >= operators.length) {
          return;
        }
        const left = reg(c),
          right = reg(d);
        const numeric = kinds.get(c) === "number" && kinds.get(d) === "number";
        expression = `${left}${operators[b]}${right}`;
        if (!numeric && b !== 6 && b !== 7) {
          const checks: string[] = [];
          if (kinds.get(c) !== "number") {
            checks.push(`typeof ${left}==="number"`);
          }
          if (kinds.get(d) !== "number") {
            checks.push(`typeof ${right}==="number"`);
          }
          expression = `${checks.join(" && ")} ? ${expression} : binary(${b},${left},${right})`;
        }
        if ((b === 0 && numeric) || (b >= 1 && b <= 5) || b >= 12) {
          kind = "number";
        }
        break;
      }
      case OP.UNARY:
        if (b && kinds.get(c) !== "number") {
          out.push(
            `if(typeof ${reg(c)}!=="number")throw Error("numeric unary operator requires a number");`
          );
        }
        expression = (b === 0 ? "!" : b === 1 ? "-" : b === 3 ? "~" : "") + reg(c);
        if (b) {
          kind = "number";
        }
        break;
      case OP.CLOSURE:
        if (instruction.length !== 3) {
          return;
        }
        expression = `vm.closure(${b})`;
        break;
      case OP.BUILTIN:
        expression = `vm.builtin(${b})`;
        if (b === imul) {
          kind = "imul";
        }
        break;
      case OP.CALL: {
        const args = instruction.slice(3).map(reg);
        if (kinds.get(b) === "imul" && args.length === 2) {
          if (kinds.get(c) !== "number" || kinds.get(d) !== "number") {
            out.push(
              `if(typeof ${args[0]}!=="number" || typeof ${args[1]}!=="number")throw Error("Math requires numbers");`
            );
          }
          expression = `Math.imul(${args})`;
          kind = "number";
        } else {
          out.push(
            `callee=${reg(b)};`,
            `if(typeof callee!=="function")throw Error("value is not callable");`,
            `${dest(a)}=callee(${args});`,
            `if(vm.onSignal && callee.builtin===1)vm.onSignal(vm.program.functions[${id}],r${a});`
          );
          kinds.delete(a);
          continue;
        }
        break;
      }
      case OP.ARRAY:
        expression = `[${instruction.slice(2).map(reg)}]`;
        break;
      case OP.OBJECT: {
        const fields = new Map<string, string>();
        const entries = ["__proto__:null"];
        for (let i = 2; i < instruction.length; i += 2) {
          const name = `field${pc}_${i}`;
          const key = instruction[i];
          if (key >= program.strings.length) {
            return;
          }
          out.push(`const ${name}=${reg(instruction[i + 1])};`);
          fields.set(program.strings[key], name);
          entries.push(`[strings[${key}]]:${name}`);
        }
        expression = `{${entries}}`;
        record = fields;
        break;
      }
      case OP.GET: {
        const field = fresh.get(b)?.get(keys.get(c));
        if (field) {
          expression = field;
        } else {
          const obj = reg(b),
            key = reg(c);
          expression = `get(${obj},${key})`;
          if (kinds.get(c) === "number") {
            expression = `${inBounds(obj, key)} ? ${obj}[${key}] : ${expression}`;
          }
        }
        break;
      }
      case OP.SET: {
        const obj = reg(a),
          key = reg(b),
          value = reg(c);
        if (kinds.get(b) === "number") {
          out.push(`if(${inBounds(obj, key)})${obj}[${key}]=${value};else`);
        }
        out.push(`set(${obj},${key},${value});`);
        continue;
      }
      default:
        return;
    }
    out.push(
      `${dest(a, !!record || op === OP.STRING || op === OP.NUMBER || kind === "imul")}=${expression};`
    );
    if (op === OP.NUMBER) {
      constants.set(a, expression);
    }
    if (record) {
      fresh.set(a, record);
    }
    if (op === OP.STRING) {
      keys.set(a, program.strings[b]);
    }
    kinds.set(a, kind);
  }
  if (!valid) {
    return;
  }
  out.push(
    flow.before[code.length],
    `throw Error("function has no return");`,
    `}finally{vm.depth--;}};`
  );
  dropUnused(code, reads, writes, removable, out);
  return out.join("\n");
}

type Assignment = { pc: number; line: number; bit: bigint };

function dropUnused(
  code: number[][],
  reads: bigint[],
  writes: bigint[],
  removable: Assignment[],
  out: string[]
) {
  // CLEAR is explicit in the portable image. A JS local needs the assignment
  // only when its cleared value is observable. Solve live registers across
  // both successors, including loop back edges, before dropping any writes.
  const live = Array<bigint>(code.length + 1).fill(0n);
  const after = (i: number) => {
    const [op, a, b] = code[i];
    if (op === OP.RETURN || op === OP.THROW) {
      return 0n;
    }
    if (op === OP.JUMP) {
      return live[a];
    }
    if (op === OP.BRANCH) {
      return live[b] | live[i + 1];
    }
    return live[i + 1];
  };
  let changed: boolean;
  do {
    changed = false;
    for (let i = code.length - 1; i >= 0; i--) {
      const next = reads[i] | (after(i) & ~writes[i]);
      if (next !== live[i]) {
        live[i] = next;
        changed = true;
      }
    }
  } while (changed);
  for (const { pc, line, bit } of removable) {
    if (!(after(pc) & bit)) {
      out[line] = "";
    }
  }
}

export async function compile(program: ZxProgram) {
  // Keep preparation bounded for large linked images. Functions outside
  // this budget continue to use the VM's ordinary lazy execution frames.
  const sources: string[] = [];
  let remaining = 4 * 1024 * 1024;
  for (const [id, fn] of program.functions.entries()) {
    const source = emit(program, fn, id);
    if (source) {
      remaining -= source.length;
      if (remaining < 0) {
        break;
      }
      sources.push(source);
    }
  }
  if (!sources.length) {
    return;
  }
  const module = new Blob(
    [
      `export default function(vm, binary, get, set, valueType, missing){\n`,
      `const compiled=[],globals=vm.globals,strings=vm.program.strings;\n`,
      sources.join("\n"),
      `\nreturn compiled;}`
    ],
    { type: "text/javascript" }
  );
  const url = URL.createObjectURL(module);
  try {
    return (await import(url)).default;
  } finally {
    URL.revokeObjectURL(url);
  }
}
