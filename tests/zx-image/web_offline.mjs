// Build one real stock pair and exercise the installed layout without a registry.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { pathToFileURL } from "node:url";
import { gzipSync } from "node:zlib";
import {
  address,
  buildEngines,
  engineParts,
  finishedEngine
} from "../../tools/web/engines.ts";

const root = path.resolve(import.meta.dirname, "../..");
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "web-offline-"));
try {
  const web = path.join(scratch, "tools/web");
  const directory = path.join(web, "engines");
  const record = buildEngines(root, directory, false, ["console"]);
  delete process.env.ZIRAN_WEB_ENGINE;
  // Reference the canonical sources so validation sees their actual bytes.
  for (const source of Object.keys(record.sources)) {
    const file = path.join(scratch, source);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.symlinkSync(path.join(root, source), file);
  }
  const manifest = path.join(web, "engines.json");
  fs.writeFileSync(manifest, JSON.stringify(record));
  const inputs = new Set();
  const load = () =>
    finishedEngine(scratch, scratch, engineParts(scratch, "console"), inputs);
  process.env.PATH = "";
  process.env.XDG_CACHE_HOME = path.join(scratch, "empty");
  assert.equal(load(), undefined);
  const wasm = path.join(scratch, "native-module.wasm");
  const provider = path.join(scratch, "native-module.mjs");
  assert(WebAssembly.validate(fs.readFileSync(wasm)));
  const { default: createModule } = await import(pathToFileURL(provider).href);
  const engine = await createModule({ wasmBinary: fs.readFileSync(wasm) });
  for (const entry of [
    "_zx_web_init",
    "_zx_web_dispose",
    "_zx_web_alloc",
    "_zx_web_free"
  ]) {
    assert.equal(typeof engine[entry], "function", entry);
  }
  const pointer = engine._zx_web_alloc(32);
  assert(pointer > 0);
  engine._zx_web_free(pointer);
  assert(!fs.existsSync(process.env.XDG_CACHE_HOME));
  const packed = path.join(directory, address(record, "console", "native-module.wasm"));
  assert(inputs.has(packed));
  fs.unlinkSync(provider);
  fs.writeFileSync(packed, gzipSync("wrong engine"));
  assert.throws(load, /does not match the SDK/);
  assert(!fs.existsSync(provider));
  fs.writeFileSync(packed, "truncated");
  assert.throws(load, /Cannot unpack/);
  fs.unlinkSync(packed);
  assert.throws(load, /Missing bundled/);
  const glue = path.join(directory, address(record, "console", "native-module.mjs"));
  fs.unlinkSync(glue);
  assert.throws(load, /Missing bundled.*console.mjs.gz/);
  fs.unlinkSync(path.join(scratch, "src/zx/runtime.h"));
  assert.throws(load, /runtime.h is missing/);
  fs.unlinkSync(manifest);
  assert.throws(load, /Missing bundled web engine record/);
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
