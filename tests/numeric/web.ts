import assert from "node:assert/strict";
import { OP, type ZxProgram, type ZxFunction } from "../../src/zx/format.ts";
import { ZX01, ZX01_TYPE } from "../../src/zx/opcodes.ts";
import { linkNumeric } from "../../src/platform/web/numeric.ts";
import { LinearMemory } from "../../src/platform/web/typed.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { compileBundle } from "../../src/platform/web/compile.ts";

const bits = new DataView(new ArrayBuffer(8));

function number(register: number, value: number) {
  bits.setFloat64(0, value, true);
  return [OP.NUMBER, register, bits.getUint32(0, true), bits.getUint32(4, true)];
}

function body(code: number[][], arity = 1): ZxFunction {
  return {
    name: 1,
    module: 0,
    arity,
    parameters: Array(arity).fill(1),
    result: 1,
    captures: 0,
    locals: arity,
    registers: 32,
    code
  };
}

function setup(code: number[][], arity = 1, words?: number[] | Uint32Array) {
  const program: ZxProgram = {
    strings: ["__c_init", "test", "boom"],
    modules: [{ id: 1, init: 0, slots: 3, exports: [] }],
    functions: [{ ...body([], 0), name: 0 }, body(code, arity)],
    root: 0,
    entry: -1,
    view: -1
  };
  const outer = [words];
  const globals = [[outer]];
  const proxies = new WeakSet<object>();
  const ids = new WeakMap<Function, number>();
  const link = () => linkNumeric(program, globals, ids, [1], proxies);
  const run = (...args: any[]) => {
    const kernel = link()?.[1];
    assert.ok(kernel, "expected an actual numeric root");
    return function () {
      return kernel(arguments, 0);
    }.apply(undefined, args);
  };
  return { program, globals, proxies, ids, link, run, outer };
}

const argument = setup([
  [OP.ARGUMENT, 0, 0],
  [OP.RETURN, 0]
]);
assert.equal(argument.run(-123), -123);
for (const value of [-0, NaN, Infinity, 0.5, 0x80000000, "2", {}]) {
  assert.equal(argument.run(value), false);
}
let coercions = 0;
assert.equal(
  argument.run({
    valueOf() {
      coercions++;
      return 1;
    }
  }),
  false
);
assert.equal(coercions, 0);

// Both successors assign the same physical register, with different constants.
const branch = setup([
  [OP.ARGUMENT, 0, 0],
  [OP.BRANCH, 0, 4],
  number(1, 9),
  [OP.JUMP, 5],
  number(1, 0.5),
  [OP.RETURN, 1]
]);
assert.equal(branch.run(1), 9);
assert.equal(branch.run(0), 0.5);
const loop = setup([
  [OP.ARGUMENT, 0, 0],
  number(1, 0),
  number(2, 1),
  [OP.ARITH, 3, 8, 1, 0],
  [OP.BRANCH, 3, 8],
  [OP.ARITH, 4, 0, 1, 2],
  [OP.MOVE, 1, 4],
  [OP.JUMP, 3],
  [OP.RETURN, 1]
]);
for (const n of [0, 1, 17]) {
  assert.equal(loop.run(n), n);
}

const word = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.RETURN, 0]
]);
assert.equal(word.run(0xffffffff), 0xffffffff);
assert.equal(word.run(-1), false);
const sum = setup([
  [OP.ARGUMENT, 0, 0],
  number(1, 1),
  [OP.I32, 2, ZX01.ADD, 0, 0, 1],
  [OP.RETURN, 2]
]);
assert.equal(sum.run(-1), 0);
assert.equal(sum.run(0x7fffffff), 0x80000000);
for (const mode of [3, 4]) {
  const convert = setup([
    [OP.ARGUMENT, 0, 0],
    [OP.I32, 1, ZX01.CONVERT, mode, 0, 31],
    [OP.RETURN, 1]
  ]);
  for (const value of [-0x80000000, -1, 0, 1, 0x7fffffff]) {
    assert.equal(
      convert.run(value),
      Runtime.prototype.i32.call(null, ZX01.CONVERT, mode, value, undefined)
    );
  }
}
const unsignedValues = [0, 1, 31, 32, 0x7fffffff, 0x80000000, 0xffffffff];
const negate = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.I32, 1, ZX01.NEG, 0, 0, 31],
  [OP.RETURN, 1]
]);
for (const value of unsignedValues) {
  assert.equal(
    negate.run(value),
    Runtime.prototype.i32.call(null, ZX01.NEG, 0, value, undefined)
  );
}
for (const operation of [
  ZX01.ADD,
  ZX01.SUB,
  ZX01.MUL,
  ZX01.BAND,
  ZX01.BOR,
  ZX01.XOR,
  ZX01.SHL,
  ZX01.LSHR,
  ZX01.ASHR
]) {
  const test = setup(
    [
      [OP.I32_ARGUMENT, 0, 0],
      [OP.I32_ARGUMENT, 1, 1],
      [OP.I32, 2, operation, 0, 0, 1],
      [OP.RETURN, 2]
    ],
    2
  );
  for (const x of unsignedValues) {
    for (const y of unsignedValues) {
      assert.equal(
        test.run(x, y),
        Runtime.prototype.i32.call(null, operation, 0, x, y)
      );
    }
  }
}
for (let mode = 0; mode < 10; mode++) {
  const test = setup(
    [
      [OP.I32_ARGUMENT, 0, 0],
      [OP.I32_ARGUMENT, 1, 1],
      [OP.I32, 2, ZX01.COMPARE, mode, 0, 1],
      [OP.BRANCH, 2, 6],
      number(3, 1),
      [OP.JUMP, 7],
      number(3, 0),
      [OP.RETURN, 3]
    ],
    2
  );
  for (const x of unsignedValues) {
    for (const y of unsignedValues) {
      assert.equal(
        test.run(x, y),
        +Runtime.prototype.i32.call(null, ZX01.COMPARE, mode, x, y)
      );
    }
  }
}
const mutable = setup([
  [OP.ARGUMENT, 0, 0],
  [OP.LOCAL_SET, 0, 0],
  [OP.LOCAL_GET, 1, 0],
  [OP.RETURN, 1]
]);
assert.equal(
  mutable.link(),
  undefined,
  "mutable locals must not be read as immutable arguments"
);
const direct = setup([
  [OP.ARGUMENT, 0, 0],
  [OP.DIRECT, 1, 2, 0],
  [OP.RETURN, 1]
]);
direct.program.functions.push(
  body([[OP.ARGUMENT, 0, 0], number(1, 3), [OP.ARITH, 2, 2, 0, 1], [OP.RETURN, 2]])
);
assert.equal(direct.run(7), 21);

// Both calls have an f64 parameter. Only the first argument is known to be
// integral. Sharing its specialization would truncate 1.5 before multiplying.
const mixedCalls = setup([
  [OP.ARGUMENT, 0, 0],
  number(1, 4),
  [OP.ARITH, 2, 4, 0, 1],
  [OP.DIRECT, 3, 2, 2],
  number(4, 1.5),
  [OP.DIRECT, 5, 2, 4],
  [OP.ARITH, 6, 0, 3, 5],
  [OP.RETURN, 6]
]);
mixedCalls.program.functions.push(
  body([
    [OP.ARGUMENT, 0, 0],
    number(1, 2),
    [OP.ARITH, 2, 2, 0, 1],
    number(3, 0),
    [OP.ARITH, 4, 17, 2, 3],
    [OP.RETURN, 4]
  ])
);
assert.equal(mixedCalls.run(7), 9);
assert.equal(mixedCalls.run(-1), 0x100000001);

const load = [
  [OP.GLOBAL_GET, 0, 0, 0],
  number(1, 0),
  [OP.GET, 2, 0, 1],
  [OP.ARGUMENT, 3, 0],
  [OP.GET, 4, 2, 3],
  [OP.RETURN, 4]
];
// Moving a literal preserves the divisor even when the source is reused.
// The checked index consumes the remainder's word and original double.
const movedDivisor = setup(
  [
    ...load.slice(0, 4),
    number(4, 2),
    [OP.MOVE, 5, 4],
    number(4, 0),
    [OP.ARITH, 6, 4, 3, 5],
    [OP.GET, 7, 2, 6],
    [OP.RETURN, 7]
  ],
  1,
  new Uint32Array([13, 21])
);
assert.equal(movedDivisor.run(3), 21);
assert.equal(movedDivisor.run(-2), 13);
assert.throws(() => movedDivisor.run(-3), /numeric operator requires numbers/);
movedDivisor.program.functions[1].code[4] = number(4, 0);
assert.equal(movedDivisor.link(), undefined, "a zero divisor can produce NaN");

// Both definitions reach the join. The selected divisor and the sign of a
// zero remainder must survive even though the same registers are reused.
const selectedDivisor = setup(
  [
    [OP.ARGUMENT, 0, 0],
    [OP.ARGUMENT, 1, 1],
    number(2, 2),
    number(3, 3),
    [OP.BRANCH, 0, 7],
    [OP.MOVE, 4, 2],
    [OP.JUMP, 8],
    [OP.MOVE, 4, 3],
    [OP.ARITH, 1, 4, 1, 4],
    [OP.RETURN, 1]
  ],
  2
);
assert.equal(selectedDivisor.run(1, 5), 1);
assert.equal(selectedDivisor.run(0, 5), 2);
assert.equal(selectedDivisor.run(0, -6), -0);

// An overwritten load still has an observable bounds check.
const unusedLoad = setup(
  [...load.slice(0, 5), number(4, 8), [OP.RETURN, 4]],
  1,
  new Uint32Array([7])
);
assert.equal(unusedLoad.run(0), 8);
assert.throws(() => unusedLoad.run(1), /numeric operator requires numbers/);

// Discarding a call's result must keep the call and all its inputs.
const written = new Uint32Array([0]);
const unusedCall = setup(
  [[OP.ARGUMENT, 0, 0], [OP.DIRECT, 1, 2, 0], number(1, 9), [OP.RETURN, 1]],
  1,
  written
);
unusedCall.program.functions.push(
  body([
    ...load.slice(0, 4),
    [OP.ARITH, 4, 17, 3, 1],
    [OP.SET, 2, 1, 4],
    [OP.RETURN, 3]
  ])
);
assert.equal(unusedCall.run(-1), 9);
assert.equal(written[0], 0xffffffff);

// The first join needs a double. A later unsigned result reusing the
// register can still feed a typed operation that requires a word.
const reusedWord = setup([
  [OP.ARGUMENT, 0, 0],
  [OP.BRANCH, 0, 4],
  number(1, 0.5),
  [OP.JUMP, 5],
  number(1, 1),
  number(2, 0),
  [OP.ARITH, 1, 17, 0, 2],
  [OP.I32, 3, ZX01.NEG, 0, 1, 31],
  [OP.RETURN, 3]
]);
for (const x of [0, 1, -1, -0x80000000]) {
  assert.equal(reusedWord.run(x), -x >>> 0);
}

// Both paths provide a checked integer index. One is a signed constant,
// the other an unsigned word. The join must keep the word and the double.
const joinedIndex = setup(
  [
    ...load.slice(0, 4),
    [OP.BRANCH, 3, 7],
    [OP.ARITH, 4, 17, 3, 1],
    [OP.JUMP, 8],
    number(4, 0),
    [OP.GET, 5, 2, 4],
    [OP.RETURN, 5]
  ],
  1,
  new Uint32Array([13, 21])
);
assert.equal(joinedIndex.run(0), 13);
assert.equal(joinedIndex.run(1), 21);
assert.throws(() => joinedIndex.run(-1));
assert.throws(() => joinedIndex.run(2));
joinedIndex.program.functions[1].code[7] = number(4, 0.5);
assert.equal(
  joinedIndex.link(),
  undefined,
  "one fractional edge invalidates the index"
);

// A larger bound on the fallthrough edge makes the product inexact. Its
// double must round before conversion to a word, even after the join.
const joinedProduct = setup([
  [OP.ARGUMENT, 0, 0],
  number(1, 2 ** 26),
  number(2, 1),
  [OP.BRANCH, 0, 6],
  [OP.ARITH, 3, 0, 2, 2],
  [OP.JUMP, 8],
  [OP.ARITH, 3, 2, 1, 1],
  [OP.ARITH, 3, 0, 3, 2],
  number(4, 3),
  [OP.ARITH, 5, 2, 3, 4],
  number(6, 0),
  [OP.ARITH, 7, 17, 5, 6],
  [OP.RETURN, 7]
]);
assert.equal(joinedProduct.run(1), 6);
assert.equal(joinedProduct.run(0), ((2 ** 52 + 1) * 3) >>> 0);

// A growing loop bound invalidates the projection already used at the header.
const growingProduct = setup([
  [OP.ARGUMENT, 0, 0],
  number(1, 1),
  number(2, 0),
  [OP.ARITH, 3, 0, 1, 2],
  [OP.BRANCH, 0, 9],
  [OP.ARITH, 3, 0, 3, 3],
  [OP.ARITH, 4, 1, 0, 1],
  [OP.ARITH, 0, 13, 4, 2],
  [OP.JUMP, 4],
  [OP.ARITH, 5, 0, 3, 1],
  number(6, 3),
  [OP.ARITH, 7, 2, 5, 6],
  [OP.ARITH, 8, 17, 7, 2],
  [OP.RETURN, 8]
]);
for (const count of [0, 2, 52]) {
  assert.equal(growingProduct.run(count), ((2 ** count + 1) * 3) >>> 0);
}

// A move must copy both representations before the source register is reused.
const movedIndex = setup(
  [
    ...load.slice(0, 4),
    number(4, 1),
    [OP.ARITH, 5, 0, 3, 4],
    [OP.MOVE, 6, 5],
    number(5, 0),
    [OP.GET, 7, 2, 6],
    [OP.RETURN, 7]
  ],
  1,
  new Uint32Array([13, 21])
);
assert.equal(movedIndex.run(-1), 13);
assert.equal(movedIndex.run(0), 21);
assert.throws(() => movedIndex.run(-2));
assert.throws(() => movedIndex.run(1));

// The callee must reconstruct the projection from its own argument, while
// retaining the original double for the bounds check.
const calledIndex = setup(
  [
    [OP.ARGUMENT, 0, 0],
    number(1, 4),
    [OP.ARITH, 2, 4, 0, 1],
    [OP.DIRECT, 3, 2, 2],
    [OP.RETURN, 3]
  ],
  1,
  new Uint32Array([13, 21])
);
calledIndex.program.functions.push(body(load));
assert.equal(calledIndex.run(5), 21);
assert.equal(calledIndex.run(-4), 13);
assert.throws(() => calledIndex.run(-1));
assert.throws(() => calledIndex.run(2));

// The entry edge supplies a signed index and the back edge an unsigned one.
// The joined double retains a separate, exact word on both paths.
const movedLoop = setup(
  [
    ...load.slice(0, 4),
    [OP.ARGUMENT, 4, 1],
    number(5, 1),
    number(6, 0),
    [OP.BRANCH, 3, 14],
    [OP.ARITH, 7, 0, 4, 5],
    [OP.ARITH, 8, 17, 7, 6],
    [OP.MOVE, 4, 8],
    [OP.ARITH, 9, 1, 3, 5],
    [OP.ARITH, 3, 13, 9, 6],
    [OP.JUMP, 7],
    [OP.GET, 10, 2, 4],
    [OP.RETURN, 10]
  ],
  2,
  new Uint32Array([13, 21])
);
assert.equal(movedLoop.run(0, 1), 21);
assert.equal(movedLoop.run(1, -1), 13);
assert.equal(movedLoop.run(3, -2), 21);
assert.throws(() => movedLoop.run(0, -1));
assert.throws(() => movedLoop.run(1, -2));

// A loop reuses the index register as a double on the incoming edge.
const widened = setup(
  [
    [OP.GLOBAL_GET, 0, 0, 0],
    number(1, 0),
    [OP.GET, 2, 0, 1],
    [OP.ARGUMENT, 3, 0],
    number(4, 0.5),
    number(5, 0),
    number(6, 1),
    number(8, 0),
    [OP.ARITH, 7, 8, 5, 3],
    [OP.BRANCH, 7, 15],
    [OP.ARITH, 4, 12, 5, 6],
    [OP.GET, 8, 2, 4],
    [OP.ARITH, 9, 0, 5, 6],
    [OP.MOVE, 5, 9],
    [OP.JUMP, 8],
    [OP.RETURN, 8]
  ],
  1,
  new Uint32Array([13, 21])
);
for (const count of [0, 1, 2, 3, 7]) {
  assert.equal(widened.run(count), count ? (count % 2 ? 13 : 21) : 0);
}
for (const factor of [65536, -65536]) {
  const outside = setup(
    [
      ...load.slice(0, 4),
      number(4, factor),
      number(5, 65536),
      [OP.ARITH, 6, 2, 4, 5],
      [OP.ARITH, 7, 0, 3, 6],
      [OP.MOVE, 9, 7],
      [OP.GET, 8, 2, 9],
      [OP.RETURN, 8]
    ],
    1,
    new Uint32Array([13, 21])
  );
  assert.ok(outside.link()?.[1], "the exact-integer projected address must link");
  assert.throws(
    () => outside.run(1),
    "check the double before wrapping its word projection"
  );
}
const fractional = setup(
  [
    ...load.slice(0, 4),
    number(4, 0.5),
    [OP.ARITH, 5, 0, 3, 4],
    [OP.GET, 6, 2, 5],
    [OP.RETURN, 6]
  ],
  1,
  new Uint32Array([13, 21])
);
assert.equal(
  fractional.link(),
  undefined,
  "fractional indexing has no exact integer projection"
);
const leaf = setup(
  [
    ...load.slice(0, -1),
    ...Array.from({ length: 16 }, () => [OP.ARITH, 4, 0, 4, 3]),
    [OP.RETURN, 4]
  ],
  1,
  new Uint32Array([13, 21])
);
assert.equal(
  compileBundle(leaf.program).usesNumeric,
  false,
  "a no-loop storage leaf must not synchronize all storage on each scalar call"
);
assert.equal(
  compileBundle(widened.program).usesNumeric,
  true,
  "storage loops remain eligible roots"
);

const initialized = setup(
  [
    [OP.CLOSURE, 0, 2],
    [OP.CALL, 1, 0],
    number(2, 0),
    [OP.GET, 3, 1, 2],
    [OP.ARGUMENT, 4, 0],
    [OP.GET, 5, 3, 4],
    [OP.RETURN, 5]
  ],
  1,
  new Uint32Array([13, 21])
);
initialized.program.functions.push(
  body(
    [
      [OP.GLOBAL_GET, 0, 0, 0],
      [OP.UNARY, 1, 0, 0],
      [OP.BRANCH, 1, 5],
      [OP.STRING, 2, 2],
      [OP.THROW, 2],
      [OP.RETURN, 0]
    ],
    0
  )
);
assert.equal(
  initialized.run(1),
  21,
  "a closed initialized-module call returns its exact storage fact"
);
const initializedKernel = initialized.link()[1];
initialized.globals[0][0] = [new Uint32Array([3, 4])];
assert.equal(
  initializedKernel([1] as any, 0),
  false,
  "replaced state must not bypass initialization through a stale storage fact"
);
initialized.globals[0][0] = initialized.outer;
initialized.program.functions[2].captures = 1;
assert.equal(initialized.link(), undefined, "captured closures remain excluded");
const storageResult = setup(
  [
    [OP.GLOBAL_GET, 0, 0, 0],
    [OP.RETURN, 0]
  ],
  0,
  new Uint32Array([7])
);
assert.equal(
  storageResult.link(),
  undefined,
  "storage facts must never replace an observable root return"
);
const uninitialized = setup(load, 1);
assert.equal(
  uninitialized.link(),
  undefined,
  "an initializer name cannot prove initialized storage"
);
for (const words of [new Uint32Array([7, 0xffffffff])]) {
  const test = setup(load, 1, words);
  const kernel = test.link()?.[1];
  assert.ok(kernel);
  function run(...args: number[]) {
    return kernel(arguments, 0);
  }
  assert.equal(run(0), 7);
  assert.equal(run(1), 0xffffffff);
  assert.throws(() => run(-1));
  assert.throws(() => run(2));
  assert.equal(kernel([0] as any, 512), false);
  words[0] = 42;
  assert.equal(run(0), 42);
  test.globals[0][0] = [words];
  assert.equal(run(0), false, "outer identity must remain stable");
  test.globals[0][0] = test.outer;
  Object.defineProperty(test.outer, "0", {
    get() {
      coercions++;
      return words;
    }
  });
  assert.equal(run(0), false);
  assert.equal(coercions, 0);
}

for (const words of [new Uint32Array([7, 9])]) {
  const store = setup(
    [
      ...load.slice(0, 4),
      number(4, 0),
      [OP.ARITH, 5, 17, 3, 4],
      [OP.SET, 2, 4, 5],
      [OP.STRING, 6, 2],
      [OP.THROW, 6]
    ],
    1,
    words
  );
  assert.throws(() => store.run(-1), /boom/);
  assert.equal(words[0], 0xffffffff, "publish stores even when the graph throws");
}
const overridden = new Uint32Array([7, 9]);
Object.defineProperties(overridden, {
  set: {
    value() {
      coercions++;
    }
  },
  length: {
    get() {
      coercions++;
      return 99;
    }
  },
  buffer: {
    get() {
      coercions++;
      return null;
    }
  }
});
assert.equal(setup(load, 1, overridden).run(1), 9);
assert.equal(coercions, 0, "typed storage checks must use intrinsic internal slots");
const resizeBuffer = new ArrayBuffer(8, { maxByteLength: 16 });
const resizing = setup(load, 1, new Uint32Array(resizeBuffer));
const resizingKernel = resizing.link()[1];
resizeBuffer.resize(4);
assert.equal(resizingKernel([0] as any, 0), false);
resizeBuffer.resize(8);
assert.equal(resizingKernel([0] as any, 0), 0);
resizeBuffer.transfer();
assert.equal(resizingKernel([0] as any, 0), false);
assert.equal(
  setup(load, 1, new Uint32Array(new SharedArrayBuffer(8))).link(),
  undefined
);

// Tagged slots can contain pointers and objects. Do not coerce them to words
// or scan every descriptor on each tiny numeric entry.
const taggedWords = [7, 9];
const tagged = setup(load, 1, taggedWords);
assert.equal(tagged.link(), undefined);
Object.defineProperty(taggedWords, "1", {
  get() {
    coercions++;
    return 9;
  }
});
assert.equal(tagged.link(), undefined);
assert.equal(coercions, 0);

for (const outerProxy of [false, true]) {
  const test = setup(load, 1, new Uint32Array([7, 9]));
  const target = outerProxy ? test.outer : test.outer[0];
  const proxy = new Proxy(target, {
    get() {
      throw Error("unexpected proxy get");
    },
    getOwnPropertyDescriptor() {
      throw Error("unexpected descriptor trap");
    }
  });
  test.proxies.add(proxy);
  if (outerProxy) {
    test.globals[0][0] = proxy;
  } else {
    test.outer[0] = proxy;
  }
  assert.equal(test.link(), undefined);
}

// A mutable binding is checked before graph execution. Unrecognized callbacks
// are never invoked while preparing a graph.
const bound = setup([
  [OP.GLOBAL_GET, 0, 0, 1],
  [OP.ARGUMENT, 1, 0],
  [OP.CALL, 2, 0, 1],
  [OP.RETURN, 2]
]);
const fn = () => {
  throw Error("callback must not execute");
};
bound.globals[0][1] = fn as any;
assert.equal(bound.link(), undefined);
bound.program.functions.push(
  body([
    [OP.ARGUMENT, 0, 0],
    [OP.RETURN, 0]
  ])
);
bound.ids.set(fn, 2);
const boundKernel = bound.link()?.[1];
assert.ok(boundKernel);
assert.equal(boundKernel([8] as any, 0), 8);
bound.globals[0][1] = (() => 12) as any;
assert.equal(boundKernel([8] as any, 0), false);

for (const words of [new Uint32Array([7, 9])]) {
  const alias = setup(
    [...load.slice(0, 5), [OP.GLOBAL_GET, 5, 1, 0], [OP.RETURN, 4]],
    1,
    words
  );
  alias.program.modules.push({ ...alias.program.modules[0] });
  const other = new Uint32Array(words.buffer);
  const outer = [other];
  alias.globals.push([outer]);
  assert.equal(alias.link(), undefined, "aliased module storage must not diverge");
}
// The current C frontend passes word arguments and reads a base address
// from a module slot. The storage identity lives on the runtime across grows.
const linear = new LinearMemory();
const base = linear.alloc(32);
const aliased = setup(load, 1, new Uint32Array(linear.bytes.buffer));
assert.ok(aliased.link());
assert.equal(
  linkNumeric(
    aliased.program,
    aliased.globals,
    aliased.ids,
    [1],
    aliased.proxies,
    linear
  ),
  undefined,
  "packed copies must not alias live linear memory"
);
const unbox = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.TYPED_UNBOX, 1, ZX01_TYPE.F64, 0],
  number(2, 0),
  [OP.I32, 3, ZX01.COMPARE, 1, 1, 2],
  [OP.TYPED_UNBOX, 4, ZX01_TYPE.BOOL, 3],
  [OP.TYPED_SELECT, 5, 4, 1, 2],
  [OP.RETURN, 5]
]);
assert.equal(unbox.run(0xffffffff), 0xffffffff);
assert.equal(unbox.run(0), 0);
unbox.program.functions[1].code[1][2] = ZX01_TYPE.BOOL;
assert.equal(unbox.link(), undefined, "a mismatched unbox must still throw in JS");
const typedLoop = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.GLOBAL_GET, 1, 0, 0],
  number(2, 0),
  number(3, 1),
  number(4, 4),
  [OP.I32, 5, ZX01.COMPARE, 6, 2, 4],
  [OP.BRANCH, 5, 12],
  [OP.I32, 6, ZX01.ADD, 0, 1, 2],
  [OP.TYPED_STORE, 0, 6, 0],
  [OP.I32, 2, ZX01.ADD, 0, 2, 3],
  [OP.I32, 0, ZX01.ADD, 0, 0, 3],
  [OP.JUMP, 5],
  [OP.TYPED_LOAD, 7, 4, 1],
  [OP.RETURN, 7]
]);
const slots = [[base]];

function linkLinear(test: ReturnType<typeof setup>) {
  return linkNumeric(test.program, slots, test.ids, [1], test.proxies, linear)?.[1];
}

assert.ok(compileBundle(typedLoop.program)?.usesNumeric);
const linkedLoop = linkLinear(typedLoop);
assert.ok(linkedLoop);
assert.equal(linkedLoop([252] as any, 0), 0xfffefdfc);
assert.equal(linear.view.getUint32(base, true), 0xfffefdfc);
linear.alloc(linear.bytes.length * 2);
assert.equal(linkedLoop([255] as any, 0), 0x020100ff);
slots[0][0]++;
assert.equal(linkedLoop([1] as any, 0), false);
assert.equal(linear.view.getUint32(base, true), 0x020100ff);
slots[0][0] = base;
const outOfRange = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.GLOBAL_GET, 1, 0, 0],
  [OP.TYPED_STORE, 2, 1, 0],
  [OP.TYPED_LOAD, 2, 4, 0],
  [OP.RETURN, 1]
]);
const checkedLoad = linkLinear(outOfRange);
assert.ok(checkedLoad);
assert.throws(() => checkedLoad([0xffffffff] as any, 0), RangeError);
assert.equal(linear.view.getUint32(base, true), 0xffffffff);
const byteRead = setup([
  [OP.I32_ARGUMENT, 0, 0],
  [OP.TYPED_LOAD, 1, 0, 0],
  [OP.RETURN, 1]
]);
assert.equal(linkLinear(byteRead), undefined, "a missing byte may return undefined");
byteRead.program.functions[1].code.splice(
  2,
  1,
  number(2, 17),
  [OP.I32, 3, ZX01.XOR, 0, 1, 2],
  [OP.RETURN, 3]
);
const byteMask = linkLinear(byteRead);
assert.ok(byteMask);
assert.equal(byteMask([0xffffffff] as any, 0), 17);
assert.equal(byteMask([base] as any, 0), 255 ^ 17);
for (const predicate of [6, 7, 8, 9]) {
  const comparison = setup([
    [OP.ARGUMENT, 0, 0],
    number(1, 0x80000000),
    number(2, 1),
    number(3, 0),
    [OP.I32, 4, ZX01.COMPARE, predicate, 0, 1],
    [OP.TYPED_SELECT, 5, 4, 2, 3],
    [OP.RETURN, 5]
  ]);
  assert.equal(
    comparison.run(-1),
    Number(Runtime.prototype.i32.call(null, ZX01.COMPARE, predicate, -1, 0x80000000))
  );
}
for (const operation of [ZX01.SREM, ZX01.UREM, ZX01.UDIV]) {
  const division = setup([
    [OP.I32_ARGUMENT, 0, 0],
    number(1, 7),
    [OP.I32, 2, operation, 0, 0, 1],
    [OP.I32, 3, ZX01.COMPARE, 0, 0, 1],
    [OP.TYPED_SELECT, 4, 3, 0, 2],
    [OP.RETURN, 4]
  ]);
  for (const x of [0, 7, 1234, 0x80000000, 0xffffffff]) {
    assert.equal(
      division.run(x),
      x === 7 ? x : Runtime.prototype.i32.call(null, operation, 0, x, 7)
    );
  }
  division.program.functions[1].code[1] = number(1, 0);
  assert.equal(division.link(), undefined);
}
console.log(
  "Web numeric arguments, joins, loops, typed operations, calls and storage guards passed"
);
