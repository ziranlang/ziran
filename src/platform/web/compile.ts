import { ASYNC_RESULT, OP, type ZxFunction, type ZxProgram } from "../../zx/format.ts";
import { VALUE_BUILTIN, ZX01, ZX01_TYPE } from "../../zx/opcodes.ts";
import { blocks, type Label } from "./flow.ts";
import { typedConst } from "./typed.ts";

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
  ">>>"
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

const { I32, I64, F32, F64 } = ZX01_TYPE;
const comparisons = ["===", "!==", "<", "<=", ">", ">=", "<", "<=", ">", ">="];
const signed64 = (x: string) => `BigInt.asIntN(64,${x})`;
const word64 = (x: string) => `BigInt.asUintN(64,${x})`;

// Direct JavaScript for the typed operations which cannot fail. The result
// equals Runtime.i32, typedWide, typedCompare and typedConvert. Undefined
// leaves an operation, such as division, to the shared runtime function.
function wordOperation(op: number, mode: number, x: string, y: string) {
  const symbol = {
    [ZX01.ADD]: "+",
    [ZX01.SUB]: "-",
    [ZX01.BAND]: "&",
    [ZX01.BOR]: "|",
    [ZX01.XOR]: "^",
    [ZX01.SHL]: "<<"
  }[op];
  if (symbol) {
    return `((${x}${symbol}${y})>>>0)`;
  }
  switch (op) {
    case ZX01.CONVERT:
      return mode === 3 ? `(${x}|0)` : mode === 4 ? x : undefined;
    case ZX01.MUL:
      return `(Math.imul(${x},${y})>>>0)`;
    case ZX01.NEG:
      return `(-${x}>>>0)`;
    case ZX01.LSHR:
      return `(${x}>>>${y})`;
    case ZX01.ASHR:
      return `((${x}>>${y})>>>0)`;
    case ZX01.COMPARE:
      return mode < 6
        ? `((${x}|0)${comparisons[mode]}(${y}|0))`
        : mode < 10
          ? `(${x}${comparisons[mode]}${y})`
          : undefined;
  }
}

function typedOperation(type: number, op: number, x: string, y: string) {
  if (type === I32) {
    return wordOperation(op, 0, x, y);
  }
  if (type === I64) {
    const wrapped = { [ZX01.ADD]: "+", [ZX01.SUB]: "-", [ZX01.MUL]: "*" }[op];
    const bits = { [ZX01.BAND]: "&", [ZX01.BOR]: "|", [ZX01.XOR]: "^" }[op];
    if (op === ZX01.SHL) {
      return word64(`${x}<<(${y}&63n)`);
    }
    if (op === ZX01.LSHR) {
      return `(${x}>>(${y}&63n))`;
    }
    if (op === ZX01.ASHR) {
      return word64(`${signed64(x)}>>(${y}&63n)`);
    }
    return wrapped
      ? word64(x + wrapped + y)
      : bits
        ? `(${x}${bits}${y})`
        : op === ZX01.NEG
          ? word64("-" + x)
          : undefined;
  }
  const symbol = {
    [ZX01.ADD]: "+",
    [ZX01.SUB]: "-",
    [ZX01.MUL]: "*",
    [ZX01.DIV]: "/",
    [ZX01.FREM]: "%"
  }[op];
  if (!symbol) {
    const name = {
      [ZX01.FLOOR]: "floor",
      [ZX01.CEIL]: "ceil",
      [ZX01.TRUNC]: "trunc",
      [ZX01.SQRT]: "sqrt"
    }[op];
    if (name) {
      const value = `Math.${name}(${x})`;
      return type === F32 ? `Math.fround(${value})` : value;
    }
    return op === ZX01.NEG ? `(-${x})` : undefined;
  }
  return type === F32 ? `Math.fround(${x}${symbol}${y})` : `(${x}${symbol}${y})`;
}

function typedComparison(type: number, predicate: number, x: string, y: string) {
  if (type === F32 || type === F64) {
    const symbol = { 0: "===", 1: "!==", 10: "<", 11: "<=", 12: ">", 13: ">=" }[
      predicate
    ];
    return symbol && `(${x}${symbol}${y})`;
  }
  const symbol = comparisons[predicate];
  if (symbol && predicate >= 2 && predicate <= 5) {
    return type === I64
      ? `(${signed64(x)}${symbol}${signed64(y)})`
      : `((${x}|0)${symbol}(${y}|0))`;
  }
  return symbol && `(${x}${symbol}${y})`;
}

function conversion(mode: number, from: number, to: number, x: string) {
  switch (mode) {
    case 0:
      return `Number(${x}&0xffffffffn)`;
    case 1:
      return word64(`BigInt(${x}|0)`);
    case 2:
      return `BigInt(${x})`;
    case 3:
    case 4:
      if (from === I32) {
        const value = mode === 3 ? `(${x}|0)` : x;
        return to === F32 ? `Math.fround(${value})` : value;
      }
      return to === F32 ? undefined : `Number(${mode === 3 ? signed64(x) : x})`;
    case 5:
    case 6:
      return to === I32 ? `${mode === 5 ? "signedWord" : "word"}(${x})` : undefined;
    case 7:
      return x;
    case 8:
      return `Math.fround(${x})`;
    case 10:
      return `(${x}>>>0)`;
  }
}

// Inline the reads and writes of C memory, as in LinearMemory. Pointers and
// dynamic values keep the shared functions.
const loads = [
  (at: string) => `vm.memory.bytes[${at}]`,
  (at: string) => `(vm.memory.view.getInt8(${at})>>>0)`,
  (at: string) => `vm.memory.view.getUint16(${at},true)`,
  (at: string) => `(vm.memory.view.getInt16(${at},true)>>>0)`,
  (at: string) => `vm.memory.view.getUint32(${at},true)`,
  (at: string) => `vm.memory.view.getBigUint64(${at},true)`,
  (at: string) => `vm.memory.view.getFloat32(${at},true)`,
  (at: string) => `vm.memory.view.getFloat64(${at},true)`,
  (at: string) => `vm.memory.view.getUint32(${at},true)`
];
const stores = [
  "",
  "setUint16",
  "setUint32",
  "setBigUint64",
  "setFloat32",
  "setFloat64"
];

// Operations that cannot fail, so no error needs their source line.
const silent = new Set([
  OP.LINE,
  OP.CLEAR,
  OP.UNDEFINED,
  OP.NULL,
  OP.BOOLEAN,
  OP.NUMBER,
  OP.STRING,
  OP.MOVE,
  OP.LOCAL_GET,
  OP.LOCAL_SET,
  OP.LOCAL_NEW,
  OP.CELL_LOCAL,
  OP.GLOBAL_GET,
  OP.GLOBAL_SET,
  OP.CLOSURE,
  OP.JUMP,
  OP.BRANCH,
  OP.RETURN
]);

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
  const calls = new Set<number>(),
    builtins = new Set<number>(),
    directs = new Map<string, number[]>();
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
    `checkFrame();`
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
    code.some(([op]) => op === OP.ARITH || op === OP.I32) &&
    !code.some(
      ([op, , id, ...captures]) =>
        op === OP.METHOD ||
        op === OP.CELL_LOCAL ||
        (op === OP.CLOSURE &&
          (captures.length > 0 || program.functions[id]?.captures !== 0))
    ) &&
    (flow.before.some((labels) => labels.some(({ kind }) => kind === "loop")) ||
      (code.filter(([op]) => op === OP.ARITH).length >= 16 &&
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
  // An error takes the line of the place that it leaves. Functions without source
  // lines have nothing to tell.
  const { lines } = fn;
  const start = lines ? `let at=0;` : "";
  out.push(
    resumable
      ? `return vm.runHostFrame((function*(){${start}${lines ? "try{" : ""}`
      : `${start}vm.depth++;try{`
  );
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
  let expanded = 0,
    line = 0;
  for (pc = 0; pc < code.length; pc++) {
    const instruction = code[pc];
    const [op, a, b, c, d] = instruction;
    if (flow.targets.has(pc)) {
      kinds.clear();
      fresh.clear();
      keys.clear();
      constants.clear();
      line = -1;
    }
    if (flow.before[pc].length) {
      out.push(...flow.before[pc].map(label));
    }
    expanded += op === OP.CLEAR ? b : instruction.length;
    if (expanded > 32768) {
      return;
    }
    if (lines && !silent.has(op) && lines[pc] !== line) {
      line = lines[pc];
      out.push(`at=${line};`);
    }
    let expression: string;
    let record: Map<string, string> | undefined;
    let kind = "",
      literal = false;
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
      case OP.ARITH: {
        if (b >= operators.length) {
          return;
        }
        const left = reg(c),
          right = reg(d);
        const numeric = kinds.get(c) === "number" && kinds.get(d) === "number";
        // The function that takes over for other operands, then its extra ones.
        const rest = instruction.slice(5).map((x, i) => (i ? reg(x) : x));
        const plain =
          b === 5 ? `power(${left},${right})` : `${left}${operators[b]}${right}`;
        if (numeric || b === 6 || b === 7) {
          expression = plain;
        } else {
          const checks = [c, d]
            .filter((r) => kinds.get(r) !== "number")
            .map((r) => `typeof ${reg(r)}==="number"`);
          const slow = `arith(${["vm", b, left, right, ...rest]})`;
          expression = `(${checks.join("&&")}?${plain}:${slow})`;
        }
        // Without such a function a Number operand rules out every other result.
        if (
          (b <= 5 || b >= 12) &&
          (numeric ||
            (!rest.length && (kinds.get(c) === "number" || kinds.get(d) === "number")))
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
          const rest = instruction.slice(4).map((x, i) => (i ? reg(x) : x));
          expression = `unary(${["vm", b, reg(c), ...rest]})`;
          if (b === 2 && !rest.length) {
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
        // A runtime returns the same function for each number. Look it up on
        // its first use, so an invalid number fails at the same place.
        builtins.add(b);
        expression = `(builtin${b}??=vm.builtin(${b}))`;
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
        directs.set(`direct${b}_${instruction.length - 3}`, [
          b,
          instruction.length - 3
        ]);
        expression = `own(direct${b}_${instruction.length - 3}(${instruction.slice(3).map(reg)}))`;
        break;
      case OP.GUARDED:
        expression = `vm.normalizeResult(vm.guarded(${b},${reg(c)},[${instruction.slice(4).map(reg)}]))`;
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
          expression = `vm.normalizeResult(${reg(b)}(${args}))`;
        } else {
          calls.add(args.length);
          expression = `invoke${args.length}(${[id, reg(b), ...args]})`;
        }
        break;
      }
      case OP.I32_ARGUMENT:
        expression = `wordArgument(arguments[${b}])`;
        kind = "number";
        break;
      case OP.I32:
        expression =
          wordOperation(b, c, reg(d), reg(instruction[5])) ??
          `vm.i32(${b},${c},${reg(d)},${reg(instruction[5])})`;
        kind = b === ZX01.COMPARE ? "" : "number";
        break;
      case OP.TYPED:
        expression =
          typedOperation(b, c, reg(d), reg(instruction[5])) ??
          `vm.typed(${b},${c},${reg(d)},${reg(instruction[5])})`;
        kind =
          (b === I32 && c !== ZX01.COMPARE) || b === F32 || b === F64 ? "number" : "";
        break;
      case OP.TYPED_COMPARE:
        expression =
          typedComparison(b, c, reg(d), reg(instruction[5])) ??
          `vm.typedCompare(${b},${c},${reg(d)},${reg(instruction[5])})`;
        break;
      case OP.TYPED_CONVERT:
        expression =
          conversion(b, c, d, reg(instruction[5])) ??
          `vm.typedConvert(${b},${c},${d},${reg(instruction[5])})`;
        kind =
          b === 7
            ? kinds.get(instruction[5])
            : b !== 9 && (d === I32 || d === F32 || d === F64)
              ? "number"
              : "";
        break;
      case OP.TYPED_CONST: {
        const value = typedConst(b, c, d);
        // A NaN keeps its bits only when the runtime reads them.
        literal = value === value;
        expression = !literal
          ? `vm.typedConst(${b},${c},${d})`
          : typeof value === "bigint"
            ? `${value}n`
            : `(${Object.is(value, -0) ? "-0" : value})`;
        kind = typeof value === "number" ? "number" : "";
        break;
      }
      case OP.TYPED_SELECT:
        expression = `(${reg(b)}?${reg(c)}:${reg(d)})`;
        break;
      case OP.TYPED_UNBOX:
        expression =
          b === ZX01_TYPE.BOOL
            ? `unboxBoolean(${reg(c)})`
            : kinds.get(c) === "number"
              ? reg(c)
              : `unboxNumber(${reg(c)})`;
        kind = b === ZX01_TYPE.BOOL ? "" : "number";
        break;
      case OP.TYPED_ARGUMENT:
        expression =
          c === F64
            ? `numberArgument(arguments[${b}])`
            : `vm.typedArgument(${c},arguments[${b}])`;
        kind = c === F64 ? "number" : "";
        break;
      case OP.TYPED_LOAD:
        expression = loads[b]?.(reg(c)) ?? `vm.load(${b},${reg(c)})`;
        break;
      case OP.TYPED_STORE:
        out.push(
          a === 0
            ? `vm.memory.bytes[${reg(b)}]=${reg(c)};`
            : stores[a]
              ? `vm.memory.view.${stores[a]}(${reg(b)},${reg(c)},true);`
              : `vm.store(${a},${reg(b)},${reg(c)});`
        );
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
      literal ||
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
    lines ? `}catch(error){throw vm.passed(error,${id},at);` : "",
    resumable
      ? `${lines ? "}" : ""}}).apply(undefined,arguments));`
      : `}finally{vm.depth--;}`,
    `}${lambda ? `}).zx${id}` : ""};`
  );
  dropUnused(code, reads, writes, removable, out);
  return { source: out.join("\n"), numeric, calls, builtins, directs };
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
  const calls = new Set<number>(),
    builtins = new Set<number>(),
    directs = new Map<string, number[]>(),
    emitted = new Set<number>();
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
      emitted.add(id);
      body.builtins.forEach((id) => builtins.add(id));
      body.directs.forEach((call, name) => directs.set(name, call));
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
    `function(vm, arith, get, set, valueType, method, spread, unary, power){`,
    `const compiled=Object.create(null),globals=vm.globals,strings=vm.program.strings,apply=vm.builtin(${callThis});`,
    // Each factory belongs to one runtime. Keep checks and numeric array
    // access in small, shared functions instead of repeating them at each use.
    `const objectPrototype=vm.objectPrototype,isArray=vm.builtin(${isArray}),objectKeys=vm.builtin(${objectKeys});`,
    `function checkFrame(){if(vm.depth>=512)vm.tooDeep();}`,
    `function badArgument(){throw Error("function argument type mismatch");}`,
    `function badCapture(){throw Error("bad capture");}`,
    `function array(items){return Object.setPrototypeOf(items,vm.arrayPrototype);}`,
    `function callMethod(obj,key,args){return vm.normalizeResult(method(obj,strings[key],args));}`,
    `function inBounds(obj,key){return Array.isArray(obj) && (key>>>0)===key && key<obj.length;}`,
    `function getIndex(obj,key){return inBounds(obj,key)?obj[key]:get(obj,key);}`,
    `function setIndex(obj,key,value){if(inBounds(obj,key))obj[key]=value;else set(obj,key,value);}`,
    // Only an object can be an array from the host.
    `function own(value){return typeof value==="object"&&value!==null?vm.normalizeResult(value):value;}`,
    `function range(){throw Error("out of range integer conversion");}`,
    `function signedWord(x){x=Math.trunc(x);return x>=-0x80000000&&x<=0x7fffffff?x>>>0:range();}`,
    `function word(x){x=Math.trunc(x);return x>=0&&x<=0xffffffff?x>>>0:range();}`,
    `function wordArgument(x){return x>>>0===x?x>>>0:vm.i32Argument(x);}`,
    `function numberArgument(x){return typeof x==="number"?x:vm.typedArgument(${F64},x);}`,
    `function unboxNumber(x){return typeof x==="number"?x:vm.typedUnbox(${F64},x);}`,
    `function unboxBoolean(x){return typeof x==="boolean"?x:vm.typedUnbox(${ZX01_TYPE.BOOL},x);}`,
    ...Array.from(builtins, (id) => `let builtin${id};`),
    // A direct call names its function by number, so nothing can observe a
    // closure. Enter the compiled body without creating one.
    ...Array.from(directs, ([name, [id, count]]) => {
      const args = names("arg", count);
      const target =
        emitted.has(id) && !program.functions[id].captures
          ? `compiled[${id}]`
          : `vm.direct(${id})`;
      return `function ${name}(${args}){return ${target}(${args});}`;
    }),
    // The page's document.all can be called, although its type is "undefined".
    `function callsAll(x){return x!==undefined&&typeof x==="undefined";}`,
    // Share checks without allocating a rest array on each VM call.
    ...Array.from(calls, (count) => {
      const args = names("arg", count);
      return [
        `function invoke${count}(${["id", "callee", ...args]}){`,
        `if(typeof callee!=="function"&&!callsAll(callee))throw new TypeError("value is not callable");`,
        `const result=callee(${args});`,
        `if(vm.onSignal && callee.builtin===1)vm.onSignal(vm.program.functions[id],result);`,
        `return vm.normalizeResult(result);}`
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
