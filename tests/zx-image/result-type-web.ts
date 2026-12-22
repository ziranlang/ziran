import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";
import reader from "../../build/zx-reader.wasm";
import { VALUE_BUILTIN } from "../../src/zx/opcodes.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

installReader(reader);
const program = decode(fs.readFileSync(process.argv[2]));
const runtime = new Runtime(program);
const resultType = runtime.builtin(VALUE_BUILTIN.RESULT_TYPE);
for (const value of [undefined, null, 5, "text", [], {}, () => 1, resultType]) {
  assert.equal(resultType(value), -1);
}
const error = { message: "a result type requires one value" };
assert.throws(() => resultType(), error);
assert.throws(() => resultType(1, 2), error);
runtime.start();
console.log("PASS web result types: host values and operand count");
