import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { isCurrentZxImage } from "../../src/zx/format.ts";
import {
  dependencyRules,
  hostCache,
  IncludeDirectories
} from "../../tools/web/host-cache.ts";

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
  // Site ccache writes relative object rules, while registration runs from the SDK.
  const batch = path.join(output, "units-0");
  const source = path.join(root, "src", "native.c");
  const register = path.join(output, "register.c");
  const rules = dependencyRules(
    "zx: ../../sdk/src/native.c \\\n ../../sdk/src/wire.h\n",
    batch
  ).concat(dependencyRules("zx: ../output/register.c\n", root));
  assert.deepEqual(rules, [[source, path.join(root, "src", "wire.h")], [register]]);
  fs.writeFileSync(source, "");
  const relative = () => hostCache(root, output, "relative", [source], []);
  relative().save(["reader.wasm"], rules, [source, register]);
  assert(relative().restore());
  const read = `zx: ${path.join(root, "src", "wire.h")}\n`;
  cache().save(["reader.wasm"], read);
  assert.equal(cache().restore(), true);
  fs.writeFileSync(target, "#define ZX01_FEATURES 1\n");
  assert.equal(cache().restore(), false);
  assert.equal(relative().restore(), false);
  fs.writeFileSync(path.join(output, "reader.wasm"), "rebuilt");
  cache().save(["reader.wasm"], read);
  assert.equal(cache().restore(), true);

  const unused = path.join(root, "src", "unrelated.h");
  const shadow = path.join(root, "src", "override.h");
  const embedded = path.join(work, "assets");
  const asset = path.join(embedded, "data.h");
  fs.mkdirSync(embedded);
  fs.writeFileSync(asset, "embedded bytes");
  fs.writeFileSync(unused, "first");
  const tracked = Object.assign(new Set<string>(), {
    includeDirectories: new IncludeDirectories()
  });
  const nested = path.join(root, "src", "frontend");
  fs.mkdirSync(nested);
  const build = () => hostCache(root, output, "preview", [], [], embedded, tracked);
  const initial = build();
  fs.writeFileSync(path.join(nested, "unrelated.go"), "package something");
  assert(tracked.includeDirectories.unchanged(nested));
  assert(!tracked.includeDirectories.unchanged(embedded));
  const added = path.join(nested, "new.h");
  fs.writeFileSync(added, "#define NEW 1");
  assert(!tracked.includeDirectories.unchanged(nested));
  fs.unlinkSync(added);
  assert.equal(initial.restore(), false);
  assert.throws(
    () => initial.save(["reader.wasm"], read, [path.join(root, "missing.c")]),
    /Missing native dependency rule/
  );
  initial.save(["reader.wasm"], read);
  fs.writeFileSync(unused, "second");
  tracked.clear();
  assert.equal(build().restore(), true, "unused header forced a relink");
  assert(!tracked.has(unused));
  assert(tracked.has(path.join(root, "src", "wire.h")));
  assert(tracked.has(asset));
  fs.writeFileSync(shadow, "new search candidate");
  assert.equal(build().restore(), false);
  fs.unlinkSync(shadow);
  fs.writeFileSync(asset, "new bytes");
  assert.equal(build().restore(), false);
  fs.writeFileSync(asset, "embedded bytes");
  fs.writeFileSync(target, "#define ZX01_FEATURES 2\n");
  const compiling = build();
  assert.equal(compiling.restore(), false);
  fs.writeFileSync(target, "#define ZX01_FEATURES 3\n");
  compiling.save(["reader.wasm"], read);
  assert.equal(build().restore(), false, "header changed during compilation");
} finally {
  if (previous === undefined) {
    delete process.env.XDG_CACHE_HOME;
  } else {
    process.env.XDG_CACHE_HOME = previous;
  }
  fs.rmSync(work, { recursive: true, force: true });
}
console.log("PASS compact web feature gate and linked-header cache invalidation");
