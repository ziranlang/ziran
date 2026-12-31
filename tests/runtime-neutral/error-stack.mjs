// Run modules/javascript/tests/error-stack.js via the real image parent initializer.
import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { compileSource } from "../../src/platform/web/compile.ts";

const image = fs.readFileSync(process.argv[2]);
for (const compiled of [false, true]) {
  const program = decode(image);
  assert.ok(
    program.parents.some(
      (parent) => parent.kind === 64 && parent.names.includes("stack")
    )
  );
  const runtime = new Runtime(program);
  const host = Object.getOwnPropertyDescriptor(Error.prototype, "stack");
  assert.deepEqual(
    Object.getOwnPropertyDescriptor(runtime.errorPrototype, "stack"),
    host
  );
  if (compiled) {
    runtime.installCompiled((0, eval)(`(${compileSource(program)})`));
  }
  await runtime.start();
  assert.equal(
    typeof Object.getOwnPropertyDescriptor(runtime.errorPrototype, "stack").get,
    "function"
  );
  assert.deepEqual(Object.getOwnPropertyDescriptor(Error.prototype, "stack"), host);
}
