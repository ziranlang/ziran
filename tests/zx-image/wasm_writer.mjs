// Compile the shared writer as a native tool and validate the module with a
// separate Wasm implementation. Rebind helpers without rewriting any bytes.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-writer-"));
try {
  const executable = path.join(work, "writer");
  execFileSync(process.env.CC || "cc", [
    "-std=c99",
    "-O2",
    "-Isrc",
    "tests/zx-image/wasm_writer.c",
    "-o",
    executable
  ]);
  const bytes = execFileSync(executable);
  assert.deepEqual(bytes, execFileSync(executable));
  const module = new WebAssembly.Module(bytes);
  assert.equal(WebAssembly.Module.imports(module).length, 130);
  for (const add of [1, 11]) {
    const t = new WebAssembly.Table({ initial: 131, element: "anyfunc" });
    const m = new WebAssembly.Memory({ initial: 1 });
    const f = Array.from({ length: 128 }, (_, index) => (n) => n + index + add);
    new WebAssembly.Instance(module, { e: { t, m }, f });
    assert.equal(t.get(129), null);
    assert.equal(t.get(130)(40), 167 + add);
  }
  console.log("PASS deterministic Wasm writer, imported and local call relocations");
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
