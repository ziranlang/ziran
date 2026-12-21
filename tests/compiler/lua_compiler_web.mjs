import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";

const prefix = path.resolve(process.argv[2]);
const { default: createModule } = await import(
  pathToFileURL(`${prefix}-native-module.mjs`).href
);
let completed = false;
const wasm = await createModule({
  wasmBinary: fs.readFileSync(`${prefix}.wasm`),
  zxHostNow: () => performance.now(),
  zxHostStarted(success) {
    assert.equal(success, 1, "compiled provider assertion failed in WebAssembly");
    completed = true;
  },
  zxHostAsyncFailed() {
    assert.fail("unexpected asynchronous failure");
  },
  zxHostAsyncStepped() {},
  zxHostWrite() {
    assert.fail("unexpected output");
  }
});
const image = fs.readFileSync(`${prefix}-web.zx`);
installReader(fs.readFileSync(path.join(path.dirname(prefix), "zx-reader.wasm")));
const program = decode(image);
const pointer = wasm._zx_web_alloc(image.length);
try {
  wasm.HEAPU8.set(image, pointer);
  assert.ok(wasm._zx_web_program_load(pointer, image.length) >= 0);
} finally {
  wasm._zx_web_free(pointer);
}
assert.ok(wasm._zx_web_init(0) >= 0);
wasm._zx_web_start();
assert.equal(completed, true);
const root = program.modules[program.root];
const index = root.exports.findIndex((entry) => program.strings[entry.name] === "ok");
assert.ok(index >= 0);
const result = wasm._zx_web_export(program.root, index);
assert.ok(result > 0);
assert.equal(wasm._zx_web_type(result), 1);
assert.equal(wasm._zx_web_number(result), 42);
wasm._zx_web_dispose();
console.log("PASS: optional Lua compiler executes in the production web Wasm host");
