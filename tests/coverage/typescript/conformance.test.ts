import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { compareFixtures } from "./conformance.ts";

test("compare every virtual root and isolate repeated module paths", () => {
  const cwd = fs.mkdtempSync(path.join(os.tmpdir(), "ts-projects-"));
  const compiler = path.resolve(import.meta.dirname, "../../../build/ziran-compile");
  const source = 'import { value } from "./lib/value"; const n: number = value;';
  try {
    const rows = compareFixtures(
      cwd,
      compiler,
      [],
      [
        {
          id: "tests/cases/conformance/valid.ts",
          files: { "lib/value.ts": "export const value = 1;", "main.ts": source }
        },
        {
          id: "tests/cases/conformance/invalid.ts",
          files: { "lib/value.ts": 'export const value = "x";', "main.ts": source }
        },
        {
          id: "tests/cases/conformance/kinds.ts",
          files: {
            "a.js": '/** @type {number} */ const n = "wrong";',
            "b.d.ts": "declare const missing: UnknownType;",
            "c.tsx": "const view = <div />;"
          }
        }
      ]
    );
    assert.equal(rows[0].expected, "lib/value.ts: accept, main.ts: accept");
    assert.equal(rows[0].status, "pass");
    assert.equal(rows[1].expected, "lib/value.ts: accept, main.ts: TS2322");
    assert.equal(rows[1].backends.ziran, "reject");
    assert.equal(rows[2].expected, "a.js: TS2322, b.d.ts: TS2304, c.tsx: TS7026");
    for (const row of rows) {
      assert.equal(row.status, row.expected === row.observed ? "pass" : "fail");
    }
  } finally {
    fs.rmSync(cwd, { recursive: true });
  }
});
