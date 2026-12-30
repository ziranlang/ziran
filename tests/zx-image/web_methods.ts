// Method registration reads its operands before writing the call result.
import assert from "node:assert/strict";
import { OP } from "../../src/zx/format.ts";
import { VALUE_BUILTIN } from "../../src/zx/opcodes.ts";
import { engineUses } from "../../tools/web/parts.ts";

function methods(...code: number[][]) {
  const fn = {
    name: 0,
    module: 0,
    arity: 0,
    parameters: [],
    result: 0,
    captures: 0,
    locals: 0,
    registers: 5,
    code
  };
  const program = {
    strings: ["\u0105a"],
    functions: [fn],
    modules: [],
    root: 0,
    entry: 0,
    view: -1
  };
  const bindings = { operations: new Set<number>(), builtins: new Set<number>() };
  return engineUses(program, bindings, { hosted: false, live: true }).methods;
}

const define = [OP.BUILTIN, 0, VALUE_BUILTIN.METHOD_DEFINE];
const packed = [OP.STRING, 1, 0];
const seven = [OP.NUMBER, 1, 0, 0x401c0000];
const call = [OP.CALL, 1, 0, 1, 2, 3, 4];
assert.deepEqual([...methods(define, packed, call, define, seven, call)], [5, 7]);
assert.deepEqual([...methods(define, packed, seven, call)], [7]);
assert.equal(methods(define, packed, [OP.STRING, 0, 0], call).size, 0);
// A dynamic method number must retain every possible method.
assert.equal(methods(define, packed, call, call).size, 0xfff);
