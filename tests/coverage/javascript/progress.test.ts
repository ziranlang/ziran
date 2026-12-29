import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { checkTest262Inputs, liveInput, test262Log } from "./progress.ts";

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

test("Test262 stops on changed live inputs before running the API suite", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "test262-inputs-"));
  try {
    const inputs = [
      "src/app.h",
      "src/compiler/frontends/c99/include/test.h",
      "src/compiler/driver.c",
      path.resolve(root, "system.h")
    ].map((name) => {
      const file = path.resolve(root, name);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, "old");
      return { path: name, sha256: createHash("sha256").update("old").digest("hex") };
    });
    fs.unlinkSync(path.join(root, inputs[2].path));
    checkTest262Inputs(root, inputs);
    fs.writeFileSync(path.join(root, inputs[0].path), "new");
    fs.unlinkSync(path.join(root, inputs[1].path));
    assert.throws(() => checkTest262Inputs(root, inputs), /app\.h, src.*test\.h\)/);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test("post-freeze checks distinguish built providers from live case inputs", () => {
  for (const source of [
    "src/ui/css/color.c",
    "src/ui/css/grid.h",
    "src/ui/html/dom.c",
    "Makefile",
    "scripts/site_coverage.py"
  ]) {
    assert.equal(liveInput(source), false, source);
  }
  for (const source of [
    "src/platform/web/execution.ts",
    "tests/coverage/javascript/cases.ts",
    "tests/coverage/typescript/browser.ts",
    "tests/coverage/run.ts",
    "tests/coverage/javascript/inventory.json",
    "src/ui/css/rules.ts",
    "src/ui/css/../other.c",
    "tests/coverage/native.ts",
    "tools/native-env"
  ]) {
    assert.equal(liveInput(source), true, source);
  }
});
