import { ASYNC_RESULT, OP, type ZxBindings, type ZxProgram } from "../../zx/format.ts";

// These instructions need the table, multiple-value and debugging machinery
// of the C executor. ARGUMENT and VARARGS also work in the browser VM.
const nativeOperations = new Set([
  OP.LUA_INDEX,
  OP.LUA_SET_INDEX,
  OP.LUA_ARITH,
  OP.LUA_UNARY,
  OP.LUA_COMPARE,
  OP.LUA_TEST,
  OP.LUA_CALL,
  OP.LUA_METHOD,
  OP.LUA_TABLE,
  OP.LUA_VALUES,
  OP.LUA_SELECT,
  OP.LUA_CONCAT,
  OP.LUA_FOR_NUMBER,
  OP.LUA_STRING,
  OP.LUA_TAILCALL,
  OP.LUA_DEBUG_INFO,
  OP.LUA_DEBUG_SCOPE
]);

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

interface WebBindings extends ZxBindings {
  operations: Set<number>;
}

export function webBindings(program?: ZxProgram): WebBindings {
  const bindings: WebBindings = {
    natives: new Set(),
    services: new Set(),
    operations: new Set()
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
  const operations = bindings.operations;
  const required =
    linked ||
    [...operations].some((op) => nativeOperations.has(op)) ||
    [...bindings.natives].some((name) => liveBindings.has(name));
  if (
    required &&
    (operations.has(OP.AWAIT) ||
      program.functions.some((fn) => fn.result === ASYNC_RESULT))
  ) {
    throw Error("async functions are unavailable in the WebAssembly C executor");
  }
  return required;
}
