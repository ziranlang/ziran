import { ASYNC_RESULT, OP, type ZxFunction, type ZxProgram } from "../../zx/format.ts";
import { VALUE_BUILTIN } from "../../zx/opcodes.ts";
import { blocks, type Label } from "./flow.ts";

function label({ kind, pc }: Label) {
  switch (kind) {
    case "block":
      return `to${pc}:{\n`;
    case "loop":
      return `loop${pc}:while(true){\n`;
    case "endBlock":
      return "}\n";
    case "endLoop":
      return "break;}\n";
  }
}

const typeOf = 19; // typeof
const isArray = 20; // Array.isArray
const objectKeys = 21; // Object.keys
const imul = 77; // ZX_BUILTIN_IMUL
const callThis = VALUE_BUILTIN.CALL_THIS;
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
  ">>>",
  " in ",
  "==",
  "!="
];
const names = (prefix: string, count: number, start = 0) =>
  Array.from({ length: count - start }, (_, i) => prefix + (i + start));

// Only numeric operands from decoded ZX records enter the generated source.
// Program strings (including property keys and function names) stay in the VM.
// Functions with suspension or unsupported control flow retain
// their normal execution frames. There is no speculative execution or replay.
function invokes(op: number) {
  return op === OP.CALL || op === OP.METHOD || op === OP.GUARDED || op === OP.DIRECT;
}

function emit(program: ZxProgram, fn: ZxFunction, id: number, services: boolean) {
  // Bound the number of JS locals, nested labels and expanded assignments.
  // A Runtime can also be constructed directly from an in-memory program.
  if (
    !isWord(fn.captures) ||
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
  if (code.length > 8192 || code.some((op) => op.length > 256 || !op.every(isWord))) {
    return;
  }
  const flow = blocks(code);
  if (!flow) {
    return;
  }
  const out: string[] = [];
  const calls = new Set<number>();
  const bits = new DataView(new ArrayBuffer(8));
  let valid = true;
  // A read of a known field on a fresh record needs only the captured
  // scalar. All other reads escape the record, so keep its original allocation.
  // This also covers C pointer temporaries made by an array subscript.
  const fresh = new Map<number, Map<string, string>>();
  const keys = new Map<number, string>();
  const constants = new Map<number, string>();
  // Each captured local has one shared cell until LOCAL_NEW starts another
  // binding. Ordinary locals can stay in JS variables even in the same frame.
  const cells = new Set(
    code.filter(([op]) => op === OP.CELL_LOCAL).map(([, , index]) => index)
  );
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
  const globalSlot = (m: number, slot: number) => {
    if (!program.modules[m] || slot >= program.modules[m].slots) {
      valid = false;
    }
    return `globals[${m}][${slot}]`;
  };
  const params = names("l", fn.arity);
  const variables = [...names("l", fn.locals, fn.arity), ...names("r", fn.registers)];
  // A concise method has its own arguments and no [[Construct]]. Generating
  // it directly avoids a forwarding closure for every lambda invocation.
  const lambda = program.strings[fn.name].startsWith("<lambda>");
  const head = lambda ? "({" : "function ";
  out.push(
    `compiled[${id}]=${fn.captures ? "captures=>" : ""}${head}zx${id}(${params}){`,
    fn.arity ? `checkFrame(${id},arguments.length,${fn.arity});` : `checkFrame();`
  );
  fn.parameters.forEach((type, i) => {
    if (type === 255) {
      return;
    }
    const mismatch =
      type === 1 ? `typeof l${i}!=="number"` : `valueType(l${i})!==${type}`;
    out.push(`if(${mismatch})badArgument();`);
  });
  // Crossing into Wasm and synchronizing C storage costs more than a few
  // scalar operations. Enter at loops and substantial scalar arithmetic blocks.
  // A storage leaf without a loop pays a full copy per call (often per pixel).
  // Small callees still compile as part of a larger numeric graph.
  const numeric =
    !fn.captures &&
    fn.parameters.every((type) => type === 1) &&
    code.some(([op]) => op === OP.BINARY || op === OP.I32) &&
    !code.some(
      ([op, , id, ...captures]) =>
        op === OP.METHOD ||
        op === OP.CELL_LOCAL ||
        (op === OP.CLOSURE &&
          (captures.length > 0 || program.functions[id]?.captures !== 0))
    ) &&
    (flow.before.some((labels) => labels.some(({ kind }) => kind === "loop")) ||
      (code.filter(([op]) => op === OP.BINARY).length >= 16 &&
        !code.some(([op]) => op === OP.GET || op === OP.SET)));
  if (numeric) {
    out.push(
      `const kernel=vm.numeric?.[${id}];`,
      `if(kernel){const result=kernel(arguments,vm.depth);if(result!==false)return result;}`
    );
  }
  // A synchronous caller may need to retain its locals across a provider wait.
  // Keep the public closure (and its constructibility) unchanged. Leaf functions
  // and images without value services use the ordinary synchronous body.
  const resumable = services && code.some(([op]) => invokes(op) || op === OP.TRY);
  out.push(resumable ? `return vm.runHostFrame((function*(){` : `vm.depth++;try{`);
  if (variables.length) {
    out.push(`let ${variables};`);
  }
  for (const index of cells) {
    if (index >= fn.locals) {
      return;
    }
    out.push(`l${index}={value:l${index}};`);
  }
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
    if (flow.before[pc].length) {
      out.push(...flow.before[pc].map(label));
    }
    expanded += op === OP.CLEAR ? b : instruction.length;
    if (expanded > 32768) {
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
        expression = cells.has(b) ? `l${b}.value` : `l${b}`;
        if (!cells.has(b) && !mutable.has(b) && fn.parameters[b] === 1) {
          kind = "number";
        }
        break;
      case OP.LOCAL_SET:
      case OP.LOCAL_NEW:
        if (a >= fn.locals) {
          return;
        }
        if (!cells.has(a)) {
          out.push(`l${a}=${reg(b)};`);
        } else if (op === OP.LOCAL_NEW) {
          out.push(`l${a}={value:${reg(b)}};`);
        } else {
          out.push(`l${a}.value=${reg(b)};`);
        }
        continue;
      case OP.CELL_LOCAL:
        expression = `l${b}`;
        break;
      case OP.CELL_CAPTURE:
      case OP.CAPTURE_GET:
      case OP.CAPTURE_SET: {
        const index = op === OP.CAPTURE_SET ? a : b;
        if (index >= fn.captures) {
          return;
        }
        const cell = `captures[${index}]`;
        out.push(`if(!${cell})badCapture();`);
        if (op === OP.CAPTURE_SET) {
          out.push(`${cell}.value=${reg(b)};`);
          continue;
        }
        expression = op === OP.CELL_CAPTURE ? cell : `${cell}.value`;
        break;
      }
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
        // Dynamic arithmetic can produce BigInt. Only propagate a Number
        // when a numeric operand rules that out on a successful operation.
        if (
          (b === 0 && numeric) ||
          (((b >= 1 && b <= 5) || (b >= 12 && b <= 17)) &&
            (kinds.get(c) === "number" || kinds.get(d) === "number"))
        ) {
          kind = "number";
        }
        break;
      }
      case OP.UNARY:
        if (!b) {
          expression = "!" + reg(c);
        } else if (kinds.get(c) === "number") {
          expression = (b === 1 ? "-" : b === 2 ? "+" : "~") + reg(c);
          kind = "number";
        } else {
          expression = `unary(${b},${reg(c)})`;
          if (b === 2) {
            kind = "number";
          }
        }
        break;
      case OP.TRY:
        expression = resumable
          ? `yield* vm.tryBlock(${reg(b)},${reg(c)},${reg(d)},false)`
          : `vm.runTry(${reg(b)},${reg(c)},${reg(d)})`;
        break;
      case OP.CLOSURE:
        expression = `vm.closure(${b},[${instruction.slice(3).map(reg)}])`;
        break;
      case OP.METHOD:
        if (c >= program.strings.length) {
          return;
        }
        expression = `callMethod(${reg(b)},${c},[${instruction.slice(4).map(reg)}])`;
        break;
      case OP.BUILTIN:
        expression = `vm.builtin(${b})`;
        if (b === typeOf) {
          kind = "typeOf";
        } else if (b === isArray) {
          kind = "isArray";
        } else if (b === objectKeys) {
          kind = "objectKeys";
        } else if (b === imul) {
          kind = "imul";
        } else if (b === callThis) {
          expression = "apply";
          kind = "apply";
        }
        break;
      case OP.DIRECT:
        expression = `vm.normalizeArray(vm.direct(${b})(${instruction.slice(3).map(reg)}))`;
        break;
      case OP.GUARDED:
        expression = `vm.normalizeArray(vm.guarded(${b},${reg(c)},[${instruction.slice(4).map(reg)}]))`;
        break;
      case OP.CALL: {
        const args = instruction.slice(3).map(reg);
        // For a known unary intrinsic, keep the original binding when it
        // escapes but avoid looking it up and dispatching on every call.
        if (kinds.get(b) === "typeOf" && args.length === 1) {
          expression = `typeof ${args[0]}`;
          kind = "string";
        } else if (kinds.get(b) === "isArray" && args.length === 1) {
          expression = `isArray(${args[0]})`;
        } else if (kinds.get(b) === "objectKeys" && args.length === 1) {
          expression = `array(objectKeys(${args[0]}))`;
        } else if (kinds.get(b) === "imul" && args.length === 2) {
          if (kinds.get(c) !== "number" || kinds.get(d) !== "number") {
            out.push(
              `if(typeof ${args[0]}!=="number" || typeof ${args[1]}!=="number")throw Error("Math requires numbers");`
            );
          }
          expression = `Math.imul(${args})`;
          kind = "number";
        } else if (kinds.get(b) === "apply" && args.length === 3) {
          expression = `vm.normalizeArray(${reg(b)}(${args}))`;
        } else {
          calls.add(args.length);
          expression = `invoke${args.length}(${[id, reg(b), ...args]})`;
        }
        break;
      }
      case OP.I32_ARGUMENT:
        expression = `vm.i32Argument(arguments[${b}])`;
        break;
      case OP.I32:
        expression = `vm.i32(${b},${c},${reg(d)},${reg(instruction[5])})`;
        break;
      case OP.TYPED:
        expression = `vm.typed(${b},${c},${reg(d)},${reg(instruction[5])})`;
        break;
      case OP.TYPED_COMPARE:
        expression = `vm.typedCompare(${b},${c},${reg(d)},${reg(instruction[5])})`;
        break;
      case OP.TYPED_CONVERT:
        expression = `vm.typedConvert(${b},${c},${d},${reg(instruction[5])})`;
        break;
      case OP.TYPED_CONST:
        expression = `vm.typedConst(${b},${c},${d})`;
        break;
      case OP.TYPED_SELECT:
        expression = `(${reg(b)}?${reg(c)}:${reg(d)})`;
        break;
      case OP.TYPED_UNBOX:
        expression = `vm.typedUnbox(${b},${reg(c)})`;
        break;
      case OP.TYPED_ARGUMENT:
        expression = `vm.typedArgument(${c},arguments[${b}])`;
        break;
      case OP.TYPED_LOAD:
        expression = `vm.load(${b},${reg(c)})`;
        break;
      case OP.TYPED_STORE:
        out.push(`vm.store(${a},${reg(b)},${reg(c)});`);
        continue;
      case OP.TYPED_MEMORY:
        expression = `vm.memoryOperation(${b},${reg(c)},${reg(d)},${reg(instruction[5])})`;
        break;
      case OP.ARGUMENT:
        expression = `arguments[${b}]`;
        break;
      case OP.VARARGS:
        if (b > fn.arity) {
          return;
        }
        expression = `array(Array.prototype.slice.call(arguments,${b}))`;
        break;
      case OP.SPREAD_ARRAY:
        if (instruction.length % 2) {
          return;
        }
        expression = `array(spread([${instruction.slice(2).map(reg)}]))`;
        break;
      case OP.ARRAY: {
        const literal = `[${instruction.slice(2).map(reg)}]`;
        expression = `array(${literal})`;
        // A method call passes a fresh argument list to CALL_THIS. Its
        // own indexed elements are the only observable part if no successor
        // reads the list. Keep the guest prototype for every escaping array.
        const builtin = code[pc + 1],
          call = code[pc + 2];
        if (
          a < fn.registers &&
          builtin?.[0] === OP.BUILTIN &&
          builtin[2] === callThis &&
          builtin[1] !== a &&
          call?.[0] === OP.CALL &&
          call.length === 6 &&
          call[2] === builtin[1] &&
          call[3] !== a &&
          call[4] !== a &&
          call[5] === a &&
          !flow.targets.has(pc + 1) &&
          !flow.targets.has(pc + 2)
        ) {
          removable.push({
            pc: pc + 2,
            line: out.length,
            bit: 1n << BigInt(a),
            replacement: `r${a}=${literal};`
          });
        }
        break;
      }
      case OP.OBJECT: {
        const fields = new Map<string, string>();
        const entries = ["__proto__:objectPrototype"];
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
          const read = kinds.get(c) === "number" ? "getIndex" : "get";
          expression = `${read}(${obj},${key})`;
        }
        break;
      }
      case OP.SET: {
        const obj = reg(a),
          key = reg(b),
          value = reg(c);
        const write = kinds.get(b) === "number" ? "setIndex" : "set";
        out.push(`${write}(${obj},${key},${value});`);
        continue;
      }
      default:
        return;
    }
    // Inline immutable operands within a basic block. Keep the write when
    // another block reads that register, including on a loop back edge.
    const constant =
      op === OP.NUMBER ||
      op === OP.STRING ||
      op === OP.UNDEFINED ||
      op === OP.NULL ||
      op === OP.BOOLEAN ||
      (op === OP.BUILTIN && b === callThis) ||
      (op === OP.MOVE && constants.has(b)) ||
      (op === OP.LOCAL_GET && !cells.has(b) && !mutable.has(b));
    const intrinsic = op === OP.BUILTIN && !!kind;
    out.push(`${dest(a, !!record || constant || intrinsic)}=${expression};`);
    if (resumable && invokes(op)) {
      out.push(`if(vm.hostPaused(r${a}))r${a}=yield* vm.resumeHost(r${a});`);
    }
    if (constant) {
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
    ...flow.before[code.length].map(label),
    `throw Error("function has no return");`,
    resumable ? `}).apply(undefined,arguments));` : `}finally{vm.depth--;}`,
    `}${lambda ? `}).zx${id}` : ""};`
  );
  dropUnused(code, reads, writes, removable, out);
  return { source: out.join("\n"), numeric, calls };
}

type Assignment = { pc: number; line: number; bit: bigint; replacement?: string };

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
  for (const { pc, line, bit, replacement } of removable) {
    if (!(after(pc) & bit)) {
      out[line] = replacement ?? "";
    }
  }
}

// A standalone build can emit the very same factory as the dynamic runner.
// Only emit() constructs executable text. Guest data stays in the ZX image.
export function compileSource(program: ZxProgram) {
  return compileBundle(program)?.source;
}

export function compileBundle(program: ZxProgram) {
  // Keep preparation bounded for large linked images. Functions outside
  // this budget continue to use the VM's ordinary lazy execution frames.
  const sources: string[] = [];
  const numeric: number[] = [];
  const calls = new Set<number>();
  const services = program.functions.some((fn) =>
    fn.code.some(([op]) => op === OP.VALUE_SERVICE || op === OP.SERVICE)
  );
  let remaining = 4 * 1024 * 1024;
  for (const [id, fn] of program.functions.entries()) {
    const body = emit(program, fn, id, services);
    if (body) {
      remaining -= body.source.length;
      if (remaining < 0) {
        break;
      }
      sources.push(body.source);
      for (const count of body.calls) {
        calls.add(count);
      }
      if (body.numeric) {
        numeric.push(id);
      }
    }
  }
  if (!sources.length) {
    return;
  }
  const source = [
    `function(vm, binary, get, set, valueType, missing, method, spread, unary){`,
    `const compiled=Object.create(null),globals=vm.globals,strings=vm.program.strings,apply=vm.builtin(${callThis});`,
    // Each factory belongs to one runtime. Keep checks and numeric array
    // access in small, shared functions instead of repeating them at each use.
    `const objectPrototype=vm.objectPrototype,isArray=vm.builtin(${isArray}),objectKeys=vm.builtin(${objectKeys});`,
    `function checkFrame(id,actual,required){`,
    `if(vm.depth===512)throw Error("function call depth exceeded");`,
    `if(actual<required)missing(id,actual);}`,
    `function badArgument(){throw Error("function argument type mismatch");}`,
    `function badCapture(){throw Error("bad capture");}`,
    `function array(items){return Object.setPrototypeOf(items,vm.arrayPrototype);}`,
    `function callMethod(obj,key,args){return vm.normalizeArray(method(obj,strings[key],args));}`,
    `function inBounds(obj,key){return Array.isArray(obj) && (key>>>0)===key && key<obj.length;}`,
    `function getIndex(obj,key){return inBounds(obj,key)?obj[key]:get(obj,key);}`,
    `function setIndex(obj,key,value){if(inBounds(obj,key))obj[key]=value;else set(obj,key,value);}`,
    // Share checks without allocating a rest array on each VM call.
    ...Array.from(calls, (count) => {
      const args = names("arg", count);
      return [
        `function invoke${count}(${["id", "callee", ...args]}){`,
        `if(typeof callee!=="function")throw new TypeError("value is not callable");`,
        `const result=callee(${args});`,
        `if(vm.onSignal && callee.builtin===1)vm.onSignal(vm.program.functions[id],result);`,
        `return vm.normalizeArray(result);}`
      ].join("\n");
    }),
    ...sources,
    `return {compiled,numeric:[${numeric}]};}`
  ].join("\n");
  return { source, usesNumeric: numeric.length > 0 };
}

declare const __ZIRAN_PRECOMPILED_IMAGE__: boolean;

export async function compile(program: ZxProgram) {
  if (
    typeof __ZIRAN_PRECOMPILED_IMAGE__ !== "undefined" &&
    __ZIRAN_PRECOMPILED_IMAGE__
  ) {
    throw Error("The standalone host already has its compiled image");
  } else {
    return compileDynamic(program);
  }
}

async function compileDynamic(program: ZxProgram) {
  const source = compileSource(program);
  if (!source) {
    return;
  }
  const module = new Blob(["export default ", source], { type: "text/javascript" });
  const url = URL.createObjectURL(module);
  try {
    return (await import(url)).default;
  } finally {
    URL.revokeObjectURL(url);
  }
}
