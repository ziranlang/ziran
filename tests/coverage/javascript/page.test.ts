import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { decode } from "../../../src/zx/format.ts";
import {
  useCExecutor,
  usesPage,
  webBindings
} from "../../../src/platform/web/execution.ts";
import { scriptProgram, test262Count } from "../conformance/scripts.ts";
import { freezeWorker } from "../freeze.ts";

test("large page images report the count from a delayed Test262 completion", () => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "test262-page-"));
  const env = { ...process.env, ZIRAN_ROOT: root };
  try {
    const worker = path.join(dir, "worker.mjs"),
      file = path.join(dir, "case.js"),
      image = path.join(dir, "case.zx");
    freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
    // The page must stay attached after main returns. Use a payload large
    // enough to expose per-byte serialization under the normal worker limit.
    const payload = "abcdefg".repeat(131072);
    const source = `const data=${JSON.stringify(payload)};
 setTimeout(() => {
   if (document.body && data.length === ${payload.length}) __checks++;
   $DONE();
 }, 0);`;
    const program = scriptProgram(
      { source, async: true, includes: [] },
      "let __checks = 0;"
    );
    fs.writeFileSync(
      file,
      `import {print} from "ziran";export function main(){\n${program}\n}`
    );
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", file, "-o", image],
      { cwd: root, env }
    );
    const bytes = fs.readFileSync(image);
    const bindings = webBindings(decode(bytes));
    assert.ok(bytes.length > 700000, `Image has ${bytes.length} bytes`);
    assert.ok(usesPage(bindings) && !useCExecutor(bindings));
    const result = execFileSync(
      process.execPath,
      ["--max-old-space-size=192", worker, image, "--test262-async"],
      { cwd: root, env, encoding: "utf8", timeout: 30000 }
    );
    assert.equal(test262Count(result.replace(/\n$/, ""), true), "1");
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
