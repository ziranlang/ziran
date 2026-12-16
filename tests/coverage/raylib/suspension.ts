// A second consumer of the host continuation API. Exercise nested calls in
// both web execution paths without requiring a display or clipboard access.
import assert from "node:assert/strict";
import { OP, type ZxProgram } from "../../../src/zx/format.ts";
import { Runtime } from "../../../src/platform/web/runtime.ts";
import { compileSource } from "../../../src/platform/web/compile.ts";

function program(): ZxProgram {
  const bodies = [
    [
      [OP.CLOSURE, 0, 1],
      [OP.GLOBAL_SET, 0, 0, 0],
      [OP.RETURN, 0]
    ],
    [
      [OP.CLOSURE, 0, 2],
      [OP.CLOSURE, 1, 4],
      [OP.CLOSURE, 2, 5],
      [OP.TRY, 3, 0, 1, 2],
      [OP.RETURN, 3]
    ],
    [
      [OP.DIRECT, 0, 3],
      [OP.DIRECT, 1, 3],
      [OP.ARRAY, 2, 0, 1],
      [OP.RETURN, 2]
    ],
    [
      [OP.VALUE_SERVICE, 0, 6],
      [OP.STRING, 1, 7],
      [OP.CALL, 2, 0, 1],
      [OP.RETURN, 2]
    ],
    [
      [OP.ARGUMENT, 0, 0],
      [OP.RETURN, 0]
    ],
    [
      [OP.VALUE_SERVICE, 0, 6],
      [OP.STRING, 1, 8],
      [OP.CALL, 2, 0, 1],
      [OP.RETURN, 2]
    ]
  ];
  return {
    root: 0,
    entry: 0,
    view: -1,
    strings: [
      "init",
      "main",
      "nested",
      "read",
      "catch",
      "finally",
      "blob",
      "text",
      "close"
    ],
    modules: [{ id: 0, slots: 1, init: 0, exports: [] }],
    functions: bodies.map((code, name) => ({
      code,
      name,
      module: 0,
      captures: 0,
      arity: 0,
      locals: 0,
      registers: 4,
      result: 255,
      parameters: []
    }))
  };
}

for (const compiled of [false, true]) {
  for (const mode of ["read", "reject", "abort", "ordinary"]) {
    const calls: unknown[] = [];
    const controller = new AbortController();
    const blob = new Blob(["▲ 😀"]);
    const ordinary = blob.text();
    const vm = new Runtime(program(), {
      callValueService(name, request) {
        assert.equal(name, "blob");
        calls.push(request);
        if (request === "close") {
          return;
        }
        if (mode === "ordinary") {
          return ordinary;
        }
        const operation = mode === "reject" ? Promise.reject("denied") : blob.text();
        return vm.suspendHostV1(operation, controller.signal);
      }
    });
    if (compiled) {
      const source = compileSource(vm.program)!;
      assert.match(source, /compiled\[2\]=/);
      vm.installCompiled(Function(`"use strict";return (${source})`)());
    }
    const ready = vm.start();
    if (mode !== "ordinary") {
      assert.deepEqual(calls, ["text"]);
    }
    if (mode === "abort") {
      controller.abort("closed");
    }
    await ready;
    const [tag, value] = vm.root as unknown[];
    if (mode === "read" || mode === "ordinary") {
      assert.equal(tag, 0);
      assert.deepEqual(calls, ["text", "text", "close"]);
      const pair = value as unknown[];
      for (const item of pair) {
        assert.equal(item, mode === "read" ? "▲ 😀" : ordinary);
      }
    } else {
      assert.equal(tag, 5);
      assert.equal(value, mode === "abort" ? "closed" : "denied");
      assert.deepEqual(calls, ["text", "close"]);
    }
  }
  // Initializers must complete in order. Inspecting a proxy to distinguish it
  // from a continuation would introduce an observable getPrototypeOf call.
  const image = program();
  image.functions[0].code.unshift([OP.DIRECT, 3, 3]);
  const proxy = new Proxy(
    {},
    {
      getPrototypeOf() {
        throw Error("Unexpected prototype access");
      }
    }
  );
  let reads = 0;
  const initialized = new Runtime(image, {
    callValueService(_, request) {
      if (request === "close") {
        return;
      }
      if (++reads === 1) {
        return initialized.suspendHostV1(
          new Blob(["start"]).text(),
          new AbortController().signal
        );
      }
      return proxy;
    }
  });
  if (compiled) {
    initialized.installCompiled(
      Function(`"use strict";return (${compileSource(image)})`)()
    );
  }
  const startup = initialized.start();
  assert.equal(reads, 1);
  await startup;
  assert.equal(reads, 3);
  assert.equal(initialized.root[1][0], proxy);
  assert.equal(initialized.root[1][1], proxy);
}
console.log("Host suspension passed in interpreted and compiled calls");
