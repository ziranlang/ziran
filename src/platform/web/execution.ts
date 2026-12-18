import { ASYNC_RESULT, OP, type ZxBindings, type ZxProgram } from "../../zx/format.ts";

// The neutral value machinery (raw tables, packs, metatable storage, tail
// requests and call inspection) only exists in the C executor; the browser
// VM has no implementation of these builtins. The range is the ZX builtin
// ABI in src/zx/runtime.h.
const machineryBuiltins = [198, 226];

// Live tables and their callbacks must stay in one executor. An image can
// import any of these providers from any frontend, including a library.
const liveBindings = new Set([
  "lua.open",
  "lua.load",
  "lua.loadstring",
  "lua.dofile",
  "lua.loadfile",
  "love.open",
  "love.ui.open"
]);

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
}

export function webBindings(program?: ZxProgram): WebBindings {
  const bindings: WebBindings = {
    natives: new Set(),
    services: new Set(),
    operations: new Set(),
    builtins: new Set()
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
      }
    }
  }
  return bindings;
}

export function useCExecutor(
  program: ZxProgram,
  bindings: WebBindings,
  linked = false
) {
  const [first, last] = machineryBuiltins;
  return (
    linked ||
    [...bindings.builtins].some((id) => id >= first && id <= last) ||
    [...bindings.natives].some((name) => liveBindings.has(name))
  );
}

export function usesAsync(program: ZxProgram, bindings: WebBindings) {
  return (
    bindings.operations.has(OP.AWAIT) ||
    program.functions.some((fn) => fn.result === ASYNC_RESULT) ||
    [...bindings.builtins].some((id) => asyncBuiltins.has(id)) ||
    (bindings.builtins.has(documentBuiltin) &&
      timers.some((name) => program.strings.includes(name)))
  );
}
