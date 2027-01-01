// Exercise the real Clang driver, including same-named units, and execute each link.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {
  buildNatives,
  emscriptenCompiler,
  PreviewInputs
} from "../../tools/web/natives.ts";
import { buildCService } from "../../tools/web/c-service.ts";

const work = fs.mkdtempSync(path.join(os.tmpdir(), "wasm-cache-"));
try {
  // Objects of the SDK and its tools for the web go here.
  process.env.BUILD_DIR = path.join(work, "sdk");
  const kept = { folder: path.join(work, "kept"), project: work };
  fs.mkdirSync(kept.folder);
  const log = path.join(work, "calls");
  const driver = path.join(work, "driver");
  process.env.REAL_CC = process.env.ZIRAN_WASM_CC || "clang";
  process.env.ZIRAN_WASM_CC = driver;
  fs.writeFileSync(
    driver,
    `#!/bin/sh
printf '%s\\n' "$*" >> "${log}"
exec "$REAL_CC" "$@"
`,
    { mode: 0o755 }
  );
  const main = path.join(work, "main.c");
  const header = path.join(work, "value.h");
  const other = path.join(work, "other/main.c");
  fs.mkdirSync(path.dirname(other));
  fs.writeFileSync(
    main,
    `int value(void);
int run(const char *a, unsigned n, char *b, unsigned size) {
  return value() + (a == b) + n + !size;
}`
  );
  fs.writeFileSync(header, "#define VALUE 11\n");
  fs.writeFileSync(path.join(work, "other/wrapper.h"), '#include "../value.h"\n');
  fs.writeFileSync(other, '#include "wrapper.h"\nint value(void){return VALUE;}\n');
  const compilations = (calls: string) => calls.split("cpp-output").length - 1;
  function check(expected: number, changed: number) {
    const wasm = path.join(work, "service.wasm");
    fs.rmSync(wasm, { force: true });
    fs.writeFileSync(log, "");
    buildCService({ entry: "run", sources: [main, other] }, wasm, undefined, kept);
    const calls = fs.readFileSync(log, "utf8");
    assert.equal(compilations(calls), changed);
    if (!changed) {
      assert.equal(calls, "");
    }
    const module = new WebAssembly.Module(fs.readFileSync(wasm));
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const { exports } = new WebAssembly.Instance(module);
    assert(exports.memory instanceof WebAssembly.Memory);
    const capacity = (exports.zx_c_capacity as CallableFunction)();
    const request = (exports.zx_c_request as CallableFunction)();
    const reply = (exports.zx_c_reply as CallableFunction)();
    assert.equal(capacity, 1024 * 1024);
    for (const offset of [request, reply]) {
      assert(offset >= 0 && offset + capacity <= exports.memory.buffer.byteLength);
    }
    assert(Math.abs(request - reply) >= capacity);
    const call = exports.zx_c_call as CallableFunction;
    assert.equal(call(0), expected);
    assert.equal(call(capacity), expected + capacity);
    assert.equal(call(capacity + 1), -1);
  }
  check(11, 3);
  check(11, 0);
  fs.writeFileSync(header, "#define VALUE 12\n");
  check(12, 1);
  fs.writeFileSync(other, "int value(void){return 13;}\n");
  check(13, 1);
  fs.writeFileSync(header, "#define VALUE 14\n");
  check(13, 0);
  console.log("PASS Wasm service reuse, source and transitive dependency invalidation");

  const wrong = path.join(work, "wrong.c");
  const invalid = path.join(work, "invalid.wasm");
  fs.writeFileSync(wrong, "int run(void){return 42;}\n");
  assert.throws(
    () => buildCService({ entry: "run", sources: [wrong] }, invalid),
    /function signature mismatch: run/
  );
  assert(!fs.existsSync(invalid));
  console.log("PASS C service memory, bounds and incompatible entry rejection");

  process.env.REAL_CC = emscriptenCompiler().command;
  process.env.EMCC = driver;
  process.env.ZIRAN_WEB_ENGINE = "build";
  process.env.ZIRAN_WEB_PREVIEW = "1";
  const output = path.join(work, "host");
  fs.mkdirSync(output);
  function build(value: number) {
    fs.writeFileSync(
      other,
      `#include <emscripten.h>
EMSCRIPTEN_KEEPALIVE int value(void){return ${value};}
`
    );
    fs.writeFileSync(log, "");
    const inputs = new PreviewInputs();
    const start = performance.now();
    buildNatives(
      process.cwd(),
      output,
      {
        initializers: [],
        sources: [other],
        includes: [],
        ports: [],
        features: ["no-patterns"]
      },
      inputs,
      [],
      false,
      kept
    );
    const calls = fs.readFileSync(log, "utf8");
    const compiled = compilations(calls);
    console.log(
      `web preview: ${compiled} compiled, ${Math.round(performance.now() - start)} ms`
    );
    assert(inputs.has(other));
    assert(![...inputs].some((file) => file.includes("/sysroot/")));
    const bytes = fs.readFileSync(path.join(output, "native-module.wasm"));
    assert(WebAssembly.validate(bytes));
    return { compiled, bytes, calls };
  }
  const first = build(1);
  assert(first.compiled > 2);
  const repeated = build(1);
  assert.match(first.calls, /^--version$/m);
  assert.equal(repeated.calls, "");
  assert.deepEqual(repeated.bytes, first.bytes);
  const edited = build(2);
  assert.equal(edited.compiled, 1);
  assert(!edited.bytes.equals(first.bytes));
  assert.equal(build(2).calls, "");
  // Probe from a fresh Node process. A process-local memo cannot serve CLI builds.
  function probe(expected: number) {
    fs.writeFileSync(log, "");
    const version = execFileSync(
      process.execPath,
      [
        "--experimental-transform-types",
        "--no-warnings",
        "--input-type=module",
        "-e",
        `import {emscriptenCompiler} from './tools/web/natives.ts'; process.stdout.write(emscriptenCompiler().version);`
      ],
      { encoding: "utf8" }
    );
    assert.match(version, /Emscripten/);
    assert.equal(fs.readFileSync(log, "utf8"), "--version\n".repeat(expected));
  }
  probe(0);
  fs.writeFileSync(
    driver,
    fs.readFileSync(driver, "utf8").replace("printf", "# changed wrapper\nprintf")
  );
  const changed = build(2);
  assert.match(changed.calls, /^--version$/m);
  assert.equal(changed.compiled, first.compiled);
  assert.deepEqual(changed.bytes, edited.bytes);
  probe(0);
  const config = path.join(work, "config");
  const sdk = path.dirname(path.dirname(fs.realpathSync(process.env.REAL_CC)));
  fs.writeFileSync(
    config,
    `LLVM_ROOT = ${JSON.stringify(path.join(sdk, "bin"))}\nBINARYEN_ROOT = ${JSON.stringify(sdk)}\n`
  );
  process.env.EM_CONFIG = config;
  probe(1);
  probe(0);
  assert.equal(build(2).compiled, first.compiled);
  assert.equal(build(2).calls, "");
  fs.appendFileSync(config, "# edited in place\n");
  const configured = build(2);
  assert.match(configured.calls, /^--version$/m);
  assert.equal(configured.compiled, first.compiled);
  assert.deepEqual(configured.bytes, edited.bytes);
  probe(0);
  fs.truncateSync(path.join(process.env.BUILD_DIR, "tools/web/emcc-version"));
  probe(1);
  probe(0);
  assert.deepEqual(fs.readdirSync(kept.folder).sort(), ["preview-host", "service"]);
  console.log(
    "PASS cross-process emcc reuse, wrapper and configuration edits, damaged cache"
  );
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
