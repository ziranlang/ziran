// The JavaScript written for a typed operation must equal the shared runtime
// function for every operand, including signed zero, NaN and range errors.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { compileSource } from "../../src/platform/web/compile.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { OP, type ZxProgram } from "../../src/zx/format.ts";
import { ZX01, ZX01_TYPE } from "../../src/zx/opcodes.ts";
import { installReader } from "../../src/zx/reader.ts";

installReader(readFileSync(process.argv[2]));
const { BOOL, I32, I64, F32, F64 } = ZX01_TYPE;

const words = [
  0, 1, 2, 31, 32, 33, 255, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff
];
const doubles = [0, -0, 0.5, -0.5, 1, -1, 1.5, NaN, Infinity, -Infinity, 5e-324, 1e308];
doubles.push(2 ** 31, 2 ** 31 - 1, -(2 ** 31), -(2 ** 31) - 1, 2 ** 32, 2 ** 32 - 1);
doubles.push(-0.9, 2 ** 53, 2 ** 63, -(2 ** 63), 2 ** 64, 16777217, 0.1);
const longs = [
  0n,
  1n,
  63n,
  64n,
  (1n << 63n) - 1n,
  1n << 63n,
  (1n << 64n) - 1n,
  1n << 32n
];
let state = 0x12345678;
const random = () => {
  state = Math.imul(state ^ (state >>> 15), 0x2c1b3c6d) + 0x9e3779b9;
  return (state ^= state >>> 13) >>> 0;
};
for (let i = 0; i < 40; i++) {
  words.push(random());
  longs.push((BigInt(random()) << 32n) | BigInt(random()));
  doubles.push((random() - 2 ** 31) / 2 ** (random() % 40));
}
const operands = {
  [BOOL]: [false, true],
  [I32]: words,
  [I64]: longs,
  [F32]: doubles.map(Math.fround),
  [F64]: doubles
};

type Case = { code: number[][]; type: number; expected: (x: any, y: any) => unknown };
const cases: Case[] = [];
let runtime: Runtime;
const operation = (code: number[], type: number, expected: Case["expected"]) =>
  cases.push({
    code: [[OP.ARGUMENT, 0, 0], [OP.ARGUMENT, 1, 1], code, [OP.RETURN, 2]],
    type,
    expected
  });
const arithmetic = [ZX01.ADD, ZX01.SUB, ZX01.MUL, ZX01.NEG];
const integer = [ZX01.SDIV, ZX01.UDIV, ZX01.SREM, ZX01.UREM, ZX01.BAND, ZX01.BOR];
integer.push(ZX01.XOR, ZX01.SHL, ZX01.LSHR, ZX01.ASHR, ...arithmetic);
const floating = [...arithmetic, ZX01.DIV, ZX01.FREM, ZX01.FLOOR, ZX01.CEIL];
floating.push(ZX01.TRUNC, ZX01.SQRT);
for (const op of integer) {
  operation([OP.I32, 2, op, 0, 0, 1], I32, (x, y) => runtime.i32(op, 0, x, y));
}
for (let mode = 0; mode < 10; mode++) {
  operation([OP.I32, 2, ZX01.COMPARE, mode, 0, 1], I32, (x, y) =>
    runtime.i32(ZX01.COMPARE, mode, x, y)
  );
}
for (const mode of [3, 4]) {
  operation([OP.I32, 2, ZX01.CONVERT, mode, 0, 1], I32, (x) =>
    runtime.i32(ZX01.CONVERT, mode, x, 0)
  );
}
for (const mode of [5, 6]) {
  operation([OP.I32, 2, ZX01.CONVERT, mode, 0, 1], F64, (x) =>
    runtime.i32(ZX01.CONVERT, mode, x, 0)
  );
}
for (const type of [I32, I64, F32, F64]) {
  const float = type === F32 || type === F64;
  for (const op of float ? floating : integer) {
    operation([OP.TYPED, 2, type, op, 0, 1], type, (x, y) =>
      runtime.typed(type, op, x, y)
    );
  }
  for (const mode of float ? [0, 1, 10, 11, 12, 13] : [0, 1, 2, 3, 4, 5, 6, 7, 8, 9]) {
    operation([OP.TYPED_COMPARE, 2, type, mode, 0, 1], type, (x, y) =>
      runtime.typedCompare(type, mode, x, y)
    );
  }
}
const conversions = [
  [0, I64, I32],
  [1, I32, I64],
  [2, I32, I64],
  [8, F64, F32]
];
conversions.push([9, I32, F32], [9, F32, I32], [9, I64, F64], [9, F64, I64]);
for (const mode of [3, 4]) {
  conversions.push(
    [mode, I32, F32],
    [mode, I32, F64],
    [mode, I64, F32],
    [mode, I64, F64]
  );
}
for (const mode of [5, 6]) {
  conversions.push(
    [mode, F32, I32],
    [mode, F64, I32],
    [mode, F32, I64],
    [mode, F64, I64]
  );
}
for (const [mode, from, to] of conversions) {
  operation([OP.TYPED_CONVERT, 2, mode, from, to, 0], from, (x) =>
    runtime.typedConvert(mode, from, to, x)
  );
}
// Loads after a store of the same width, at an address which is not aligned.
for (const [kind, store, type] of [
  [0, 0, I32],
  [1, 0, I32],
  [2, 1, I32],
  [3, 1, I32],
  [4, 2, I32],
  [5, 3, I64],
  [6, 4, F32],
  [7, 5, F64]
]) {
  cases.push({
    code: [
      [OP.ARGUMENT, 0, 0],
      [OP.TYPED_CONST, 1, I32, 1027, 0],
      [OP.TYPED_STORE, store, 1, 0],
      [OP.TYPED_LOAD, 2, kind, 1],
      [OP.RETURN, 2]
    ],
    type,
    expected: (x) => {
      runtime.store(store, 2051, x);
      return runtime.load(kind, 2051);
    }
  });
}
const constants: [number, number, number][] = [
  [BOOL, 0, 0],
  [BOOL, 1, 0],
  [I32, 0xffffffff, 0],
  [I64, 0xffffffff, 0x80000000],
  [F32, 0x80000000, 0],
  [F32, 0x7fc00001, 0],
  [F64, 0, 0x80000000],
  [F64, 0, 0x7ff00000],
  [F64, 1, 0x7ff80000]
];
for (const constant of constants) {
  cases.push({
    code: [
      [OP.TYPED_CONST, 2, ...constant],
      [OP.RETURN, 2]
    ],
    type: BOOL,
    expected: () => runtime.typedConst(...constant)
  });
}
for (const type of [BOOL, I32, F64]) {
  cases.push({
    code: [
      [OP.ARGUMENT, 0, 0],
      [OP.TYPED_UNBOX, 2, type, 0],
      [OP.RETURN, 2]
    ],
    type: F64,
    expected: (x) => runtime.typedUnbox(type, x)
  });
}
for (const type of [I32, I64, F32, F64]) {
  cases.push({
    code: [
      [OP.TYPED_ARGUMENT, 2, 0, type],
      [OP.RETURN, 2]
    ],
    type: F64,
    expected: (x) => runtime.typedArgument(type, x)
  });
}
cases.push({
  code: [
    [OP.I32_ARGUMENT, 2, 0],
    [OP.RETURN, 2]
  ],
  type: F64,
  expected: (x) => runtime.i32Argument(x)
});

const base = { name: 1, module: 0, result: 0, captures: 0, registers: 3 };
const program: ZxProgram = {
  strings: ["__c_init", "test"],
  modules: [{ id: 1, init: 0, slots: 1, exports: [] }],
  functions: [
    { ...base, name: 0, arity: 0, parameters: [], locals: 0, code: [] },
    ...cases.map(({ code }) => ({
      ...base,
      arity: 2,
      parameters: [255, 255],
      locals: 2,
      code
    }))
  ],
  root: 0,
  entry: -1,
  view: -1
};
runtime = new Runtime(program);
runtime.memory.alloc(4096);
runtime.installCompiled(Function(`"use strict";return (${compileSource(program)})`)());
const outcome = (run: () => unknown) => {
  try {
    return { value: run() };
  } catch (error) {
    return { error: (error as Error).message };
  }
};
let count = 0;
cases.forEach(({ code, type, expected }, i) => {
  const run = (runtime as any).compiled[i + 1];
  assert.equal(typeof run, "function", JSON.stringify(code));
  for (const x of operands[type]) {
    for (const y of operands[type]) {
      // deepStrictEqual tells -0 from 0 and compares NaN as equal.
      assert.deepStrictEqual(
        outcome(() => run(x, y)),
        outcome(() => expected(x, y)),
        `${JSON.stringify(code)} ${String(x)} ${String(y)}`
      );
      count++;
    }
  }
});
console.log(`${cases.length} typed operations, ${count} operand pairs: PASS`);
