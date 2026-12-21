import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";
import reader from "../../build/zx-reader.wasm";
import { VALUE_BUILTIN } from "../../src/zx/opcodes.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

installReader(reader);
const runtime = new Runtime(decode(fs.readFileSync(process.argv[2])));
const operation = runtime.builtin(VALUE_BUILTIN.HANDLE_CALL);
assert.equal(operation.arity, 2);
let bodyCalls = 0,
  handlerCalls = 0;
assert.throws(
  () =>
    operation(
      () => {
        bodyCalls++;
      },
      () => {
        handlerCalls++;
      }
    ),
  {
    name: "SharedEngineRequired",
    message:
      "HANDLE_CALL requires the shared C engine; this web runner does not include it"
  }
);
assert.equal(bodyCalls, 0);
assert.equal(handlerCalls, 0);
console.log("PASS web HANDLE_CALL: named shared-engine requirement before execution");
