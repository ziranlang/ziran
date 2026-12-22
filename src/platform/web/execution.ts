import { VALUE_BUILTIN } from "../../zx/opcodes.ts";
import { ASYNC_RESULT, OP, type ZxBindings, type ZxProgram } from "../../zx/format.ts";
import { browserBuiltin } from "./operations.ts";
import { Memory } from "./typed.ts";

export class CompatibilityModuleUnavailable extends Error {
  constructor(native: string) {
    const module = native.split(".", 1)[0];
    const display = module.charAt(0).toUpperCase() + module.slice(1);
    super(`${display} support lives in ziran/${module} (unlinked native ${native})`);
    this.name = "CompatibilityModuleUnavailable";
  }
}

// Live tables and their callbacks must stay in one executor. An image can
// import any of these providers from any frontend, including a library.
const liveBindings = new Set(["love.open", "love.ui.open"]);

// Promise construction, combinators, Array.fromAsync, dynamic import, async
// context and delays use the ZX scheduler. The numeric identifiers are the ZX
// builtin ABI in src/zx/runtime.h.
const asyncBuiltins = new Set([
  58, 59, 60, 61, 62, 63, 98, 99, 100, 101, 102, 113, 192, 194, 195, 196
]);
const documentBuiltin = 56;
const timers = ["setTimeout", "setInterval", "queueMicrotask"];

interface WebBindings extends ZxBindings {
  operations: Set<number>;
  builtins: Set<number>;
  memory: Set<number>;
}

export function webBindings(program?: ZxProgram): WebBindings {
  const bindings: WebBindings = {
    natives: new Set(),
    services: new Set(),
    operations: new Set(),
    builtins: new Set(),
    memory: new Set()
  };
  // A predecoded program can also be passed directly to buildWeb.
  if (!program) {
    return bindings;
  }
  for (const fn of program.functions) {
    for (const instruction of fn.code) {
      bindings.operations.add(instruction[0]);
      if (instruction[0] === OP.NATIVE) {
        bindings.natives.add(program.strings[instruction[2]]);
      } else if (instruction[0] === OP.BUILTIN) {
        bindings.builtins.add(instruction[2]);
      } else if (instruction[0] === OP.TYPED_MEMORY) {
        bindings.memory.add(instruction[2]);
      }
    }
  }
  return bindings;
}

// Value fibers, which Lua coroutines run on, need the C engine and its stack
// switching.
function usesFibers(bindings: WebBindings) {
  return Object.entries(VALUE_BUILTIN).some(
    ([name, id]) => name.startsWith("FIBER_") && bindings.builtins.has(id)
  );
}

// Awaitables and jobs run on a queue of the executor.
function usesAwaitables(bindings: WebBindings) {
  return Object.entries(VALUE_BUILTIN).some(
    ([name, id]) => /^(AWAITABLE_|JOB_|TASK_)/.test(name) && bindings.builtins.has(id)
  );
}

export function useCExecutor(
  program: ZxProgram,
  bindings: WebBindings,
  linked = false
) {
  return (
    linked ||
    [...bindings.builtins].some((id) => !browserBuiltin(id)) ||
    bindings.memory.has(Memory.Bytes) ||
    [...bindings.natives].some((name) => liveBindings.has(name))
  );
}

const creators = ["createElement", "createElementNS", "createTextNode"];

// The Wasm engine has no DOM. A function that names document and creates an
// element cannot work there, so the build says which operation asked for the
// engine. A document that reaches its use another way fails when it runs.
export function requireDocument(program: ZxProgram, bindings: WebBindings) {
  const creates = program.functions.some(
    ({ code }) =>
      code.some(
        ([op, , id]) => op === OP.NATIVE && program.strings[id] === "html.document"
      ) &&
      code.some(
        ([op, , id]) => op === OP.STRING && creators.includes(program.strings[id])
      )
  );
  if (!creates) {
    return;
  }
  const missing = Object.entries(VALUE_BUILTIN)
    .filter(([, id]) => bindings.builtins.has(id) && !browserBuiltin(id))
    .map(([name]) => name);
  if (bindings.memory.has(Memory.Bytes)) {
    missing.push("BYTES");
  }
  if (missing.length) {
    throw new Error(
      `this page creates elements with document, but ${missing.join(", ")} ` +
        "exist only in the WebAssembly engine, which has no DOM. Show the page in a " +
        "<window>, or leave out the module that uses them"
    );
  }
}

export function usesAsync(program: ZxProgram, bindings: WebBindings) {
  return (
    bindings.operations.has(OP.AWAIT) ||
    program.functions.some((fn) => fn.result === ASYNC_RESULT) ||
    [...bindings.builtins].some((id) => asyncBuiltins.has(id)) ||
    usesFibers(bindings) ||
    usesAwaitables(bindings) ||
    (bindings.builtins.has(documentBuiltin) &&
      timers.some((name) => program.strings.includes(name)))
  );
}
