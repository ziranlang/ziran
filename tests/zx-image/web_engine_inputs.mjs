// EMCC_CORES=2 BINARYEN_CORES=2 node --experimental-transform-types tests/zx-image/web_engine_inputs.mjs
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { mock } from "node:test";
import { gunzipSync } from "node:zlib";
import {
  address,
  buildEngines,
  engineInputs,
  staleInput,
  finishedEngine,
  engineParts
} from "../../tools/web/engines.ts";
import { webTools } from "../../tools/web/host-cache.ts";

const root = path.resolve(import.meta.dirname, "../..");
const legacy = JSON.parse(fs.readFileSync(path.join(root, "tools/web/engines.json")));
if (!legacy.format) {
  assert.equal(
    address(legacy, "console", "native-module.wasm"),
    "api/packages/ziran/generic/web-engine/9f8de1eeff87fcccbe3161eef42142a4702d0a80ad85aa252bbc66c8214054d1/console.wasm.gz"
  );
  assert.deepEqual(engineInputs(legacy, "console"), Object.keys(legacy.sources));
}
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "engine-inputs-"));
try {
  process.env.BUILD_DIR = scratch;
  const record = buildEngines(root, scratch);
  delete process.env.ZIRAN_WEB_ENGINE;
  const engines = path.join(webTools(), "engines");
  assert.equal(Object.keys(record.variants).length, 8);
  const gpu = "src/platform/web/gpu.c";
  for (const [name, files] of Object.entries(record.engines)) {
    const inputs = engineInputs(record, name);
    console.log(name, inputs.length);
    assert(inputs.includes("src/zx/runtime.h"));
    assert.equal(inputs.includes(gpu), name.startsWith("view"));
    assert.equal(inputs.includes("src/zx/pattern.c"), name.endsWith("-patterns"));
    assert.equal(staleInput(root, record, name), undefined);
    for (const file of Object.keys(files)) {
      const bytes = gunzipSync(
        fs.readFileSync(path.join(scratch, address(record, name, file)))
      );
      fs.mkdirSync(path.join(engines, name), { recursive: true });
      fs.writeFileSync(path.join(engines, name, file), bytes);
    }
  }
  const damaged = structuredClone(record);
  damaged.variants.console.inputs = damaged.variants.console.inputs.filter(
    (file) => file !== "src/zx/runtime.h"
  );
  assert.throws(() => engineInputs(damaged, "console"), /Invalid/);
  const read = fs.readFileSync;
  // Simulate edits without touching the shared SDK or the published record.
  mock.method(fs, "readFileSync", (file, ...args) => {
    if (file === path.join(root, "tools/web/engines.json")) {
      return JSON.stringify(record);
    }
    if (file === path.join(root, gpu)) {
      return "changed";
    }
    return read(file, ...args);
  });
  const tracked = new Set();
  assert.equal(
    finishedEngine(root, scratch, engineParts(root, "console"), tracked),
    undefined
  );
  assert(!tracked.has(path.join(root, gpu)));
  assert(tracked.has(path.join(root, "src/zx/runtime.h")));
  assert.match(
    finishedEngine(root, scratch, engineParts(root, "view")),
    /gpu.c changed/
  );
  const stat = fs.statSync;
  mock.method(fs, "statSync", (file, ...args) =>
    file === path.join(root, "src/zx/runtime.h") ? undefined : stat(file, ...args)
  );
  assert.match(staleInput(root, record, "console"), /runtime.h is missing/);
} finally {
  mock.restoreAll();
  fs.rmSync(scratch, { recursive: true, force: true });
}
