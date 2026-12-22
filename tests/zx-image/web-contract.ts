import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { isCurrentZxImage } from "../../src/zx/format.ts";
import { hostCache } from "../../tools/web/host-cache.ts";

// Test real image headers at nonzero offsets, including both descriptor revisions.
const image = fs.readFileSync("spec/zx-spec/examples/library.zx");
const storage = new Uint8Array(image.length + 7);
storage.set(image, 7);
const slice = storage.subarray(7);
const header = new DataView(slice.buffer, slice.byteOffset, 16);
for (const revision of [1, 2]) {
  header.setUint32(4, revision, true);
  for (const features of [0, 1, 2, 3, 4, 5, 6, 7, 8, 0xffffffff]) {
    header.setUint32(12, features, true);
    assert.equal(isCurrentZxImage(slice), features === 7);
  }
}
assert.equal(isCurrentZxImage(slice.subarray(0, 15)), false);

// A linked runtime header must invalidate a previously saved browser host.
const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-web-contract-"));
const previous = process.env.XDG_CACHE_HOME;
try {
  process.env.XDG_CACHE_HOME = path.join(work, "cache");
  const root = path.join(work, "sdk");
  const output = path.join(work, "output");
  fs.mkdirSync(path.join(root, "src"), { recursive: true });
  fs.mkdirSync(output);
  const target = path.join(work, "wire.h");
  fs.writeFileSync(target, "#define ZX01_FEATURES 0\n");
  fs.symlinkSync(target, path.join(root, "src", "wire.h"));
  fs.writeFileSync(path.join(output, "reader.wasm"), "first build");
  const cache = () => hostCache(root, output, "reader", [], []);
  const read = `zx: ${path.join(root, "src", "wire.h")}\n`;
  cache().save(["reader.wasm"], read);
  assert.equal(cache().restore(), true);
  fs.writeFileSync(target, "#define ZX01_FEATURES 1\n");
  assert.equal(cache().restore(), false);
  fs.writeFileSync(path.join(output, "reader.wasm"), "rebuilt");
  cache().save(["reader.wasm"], read);
  assert.equal(cache().restore(), true);
} finally {
  if (previous === undefined) {
    delete process.env.XDG_CACHE_HOME;
  } else {
    process.env.XDG_CACHE_HOME = previous;
  }
  fs.rmSync(work, { recursive: true, force: true });
}
console.log("PASS compact web feature gate and linked-header cache invalidation");
