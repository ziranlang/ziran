import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { test262Log } from "./progress.ts";

test("interrupted Test262 diagnostics retain case identity and frozen inputs", () => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "test262-log-"));
  const file = path.join(directory, "partial.jsonl");
  const freeze = {
    seed: 262,
    selected: 4,
    capture_sha256: "capture",
    artifacts: { runner: "runner" }
  };
  try {
    assert.equal(test262Log(undefined, freeze), undefined);
    fs.symlinkSync(import.meta.dirname, path.join(directory, "checkout"));
    assert.throws(
      () => test262Log(path.join(directory, "checkout", "log"), freeze),
      /outside/
    );
    const log = test262Log(file, freeze)!;
    const failed = {
      id: "test/b.js",
      status: "fail" as const,
      detail: "native\nobserved 0",
      backends: { zx: "pass", native: "fail" }
    };
    const unresolved = { id: "test/a.js", status: "unresolved" as const };
    try {
      log.record(1, failed);
      log.record(0, unresolved);
      assert.throws(() => test262Log(file, freeze), /EEXIST/);
      assert.deepEqual(
        fs
          .readFileSync(file, "utf8")
          .trim()
          .split("\n")
          .map((line) => JSON.parse(line)),
        [
          { diagnostic: "Test262", ...freeze },
          { index: 1, result: failed },
          { index: 0, result: unresolved }
        ]
      );
    } finally {
      log.close();
    }
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
});
