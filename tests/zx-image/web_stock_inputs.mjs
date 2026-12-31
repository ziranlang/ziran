// A source can change between compilation and the first digest, including
// when preparing just one variant. Leave the shared checkout untouched.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { mock } from "node:test";
import { buildStock } from "../../tools/web/stock.ts";

const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-stock-inputs-"));
const root = path.resolve(import.meta.dirname, "../..");
try {
  const stat = fs.statSync;
  for (const [input, target] of [
    ["package-lock.json", "shell-console.pack"],
    ["src/zx/compiled.c", "console.pack"]
  ]) {
    const file = path.join(root, input);
    const previous = path.join(work, target);
    fs.writeFileSync(previous, "previous");
    const change = mock.method(fs, "statSync", (name, ...args) => {
      const result = stat(name, ...args);
      if (name === file && typeof result?.ctimeMs === "number") {
        result.ctimeMs = Date.now() + 1000;
      }
      return result;
    });
    await assert.rejects(buildStock(work, ["console"]), (error) =>
      error.message.includes(`input changed during preparation: ${file}`)
    );
    change.mock.restore();
    assert.equal(fs.readFileSync(previous, "utf8"), "previous");
    console.log("PASS refused changed input", input);
  }
} finally {
  mock.restoreAll();
  fs.rmSync(work, { recursive: true, force: true });
}
