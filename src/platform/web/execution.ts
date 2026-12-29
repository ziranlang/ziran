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

// Promise construction, combinators, Array.fromAsync, dynamic import, async
// context and delays use the ZX scheduler. The numeric identifiers are the ZX
// builtin ABI in src/zx/runtime.h.
const asyncBuiltins = new Set([
  58, 59, 60, 61, 62, 63, 98, 99, 100, 101, 102, 113, 192, 194, 195, 196
]);
const documentBuiltin = 56;
// querySelector, getElementById, DOMParser and Document.parseHTMLUnsafe can
// appear without an explicit html.document import.
const parserBuiltins = [87, 88];
const pageBuiltins = [54, 55, ...parserBuiltins];
const timers = ["setTimeout", "setInterval", "requestAnimationFrame", "queueMicrotask"];

interface WebBindings extends ZxBindings {
  operations: Set<number>;
  builtins: Set<number>;
  bytes: boolean;
  memory: Set<number>;
}

// Whether an import is called at once with an operand: html.document(true) only asks
// whether the program shows a page and uses nothing of it.
function asksForPage(program: ZxProgram, load: number[], next?: number[]) {
  return (
    program.strings[load[2]] === "html.document" &&
    next?.[0] === OP.CALL &&
    next[2] === load[1] &&
    next.length === 4
  );
}

// The calls of C to a terminal or the scheduler send byte strings to natives that no
// page has, so such a function ends without them in every runner.
const absent = ["host.terminal", "host.scheduler"];

function makesBytes(program: ZxProgram, code: ZxProgram["functions"][number]["code"]) {
  return (
    code.some(([op, , id]) => op === OP.TYPED_MEMORY && id === Memory.Bytes) &&
    !code.some(([op, , id]) => op === OP.NATIVE && absent.includes(program.strings[id]))
  );
}

export function webBindings(program?: ZxProgram): WebBindings {
  const bindings: WebBindings = {
    natives: new Set(),
    services: new Set(),
    operations: new Set(),
    builtins: new Set(),
    memory: new Set(),
    bytes: false
  };
  // A predecoded program can also be passed directly to buildWeb.
  if (!program) {
    return bindings;
  }
  for (const fn of program.functions) {
    bindings.bytes ||= makesBytes(program, fn.code);
    for (const [at, instruction] of fn.code.entries()) {
      bindings.operations.add(instruction[0]);
      if (
        instruction[0] === OP.NATIVE &&
        asksForPage(program, instruction, fn.code[at + 1])
      ) {
        // Every engine knows whether it runs in a page.
      } else if (instruction[0] === OP.NATIVE) {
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

// Whether a program works with the elements of the page itself. Timers and the clock,
// which come from document too, have an operation of their own.
export function usesPage(bindings: WebBindings) {
  return (
    bindings.natives.has("html.document") ||
    pageBuiltins.some((id) => bindings.builtins.has(id))
  );
}

// Programs run in the C engine, which translates their busy functions to Wasm. It has
// no DOM, so a program that uses the page runs in the browser runner, unless it needs
// an operation that only the engine has. ENGINE names the natives whose modules keep
// their values and callbacks in the engine, as their native.json declares. The preview
// cache in src/compiler/driver/build.c makes the same choice.
export function useCExecutor(
  bindings: WebBindings,
  linked = false,
  engine: string[] = []
) {
  return (
    linked ||
    !usesPage(bindings) ||
    [...bindings.builtins].some((id) => needsEngine(bindings, id)) ||
    bindings.bytes ||
    engine.some((name) => bindings.natives.has(name))
  );
}

// Resuming and yielding only happen in a program that starts fibers. A runtime keeps
// that code linked when nothing starts one, and it is then never reached.
function needsEngine(bindings: WebBindings, id: number) {
  const { FIBER_NEW, FIBER_RESUME, FIBER_YIELD } = VALUE_BUILTIN;
  return (
    !browserBuiltin(id) &&
    ((id !== FIBER_RESUME && id !== FIBER_YIELD) || bindings.builtins.has(FIBER_NEW))
  );
}

const creators = ["createElement", "createElementNS", "createTextNode"];

// The Wasm engine has no DOM. It can only answer a page that looks its host
// element up, so a program that names document and also creates elements stops
// here, with the operation that asked for the engine. A name put together at
// run time fails when the page runs.
export function requireDocument(program: ZxProgram, bindings: WebBindings) {
  const creates =
    bindings.natives.has("html.document") &&
    program.functions.some(({ code }) =>
      code.some(
        ([op, , id]) => op === OP.STRING && creators.includes(program.strings[id])
      )
    );
  const parses = parserBuiltins.some((id) => bindings.builtins.has(id));
  if (!creates && !parses) {
    return;
  }
  const missing = Object.entries(VALUE_BUILTIN)
    .filter(([, id]) => bindings.builtins.has(id) && needsEngine(bindings, id))
    .map(([name]) => name);
  if (bindings.bytes) {
    missing.push("BYTES");
  }
  if (missing.length) {
    const action = creates ? "creates elements with document" : "parses a document";
    throw new Error(
      `this page ${action}, but ${missing.join(", ")} ` +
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
