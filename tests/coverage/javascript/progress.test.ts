import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { Worker } from "node:worker_threads";
import { freezeApiWorker } from "./api-worker.ts";
import { commands } from "./commands.ts";
import {
  checkTest262Inputs,
  lateInput,
  liveInput,
  stagedHashes,
  test262Log
} from "./progress.ts";

test("staging ignores only compiler-exclusive module inputs", () => {
  const asm = "modules/asm/portable_mapping.inc";
  const shared = "modules/bytes/ieee754.h";
  const driver = "tests/coverage/javascript/run.ts";
  const capture = (hash: string, built = [asm]) => ({
    inputs: [
      { path: asm, sha256: hash },
      { path: shared, sha256: "runtime" },
      { path: driver, sha256: "driver" }
    ],
    compiler_modules: built
  });
  const before = stagedHashes(capture("old"));
  assert.deepEqual(before, [
    [shared, "runtime"],
    [driver, "driver"]
  ]);
  assert.deepEqual(stagedHashes(capture("new")), before);
  assert.notDeepEqual(stagedHashes(capture("old", [])), before);
  assert.deepEqual(stagedHashes(capture("new", [asm, driver])), before);
  const changed = capture("new");
  changed.inputs[1].sha256 = "changed";
  assert.notDeepEqual(stagedHashes(changed), before);
});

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

test("a started run ignores loaded sources but still checks files it opens later", () => {
  for (const source of [
    "package.json",
    "tests/coverage/javascript/cases.ts",
    "tests/coverage/typescript/programs.ts",
    "src/platform/web/execution.ts",
    "tools/native-env"
  ]) {
    assert.equal(lateInput(source), false, source);
  }
  for (const source of [
    "/usr/include/libxml2/libxml/tree.h",
    "node_modules/playwright-core/index.js",
    "tests/coverage/conformance/collector.c"
  ]) {
    assert.equal(lateInput(source), true, source);
  }
});

test("the frozen API worker starts outside the checkout and reads its given reader", async () => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "api-worker-"));
  const reader = path.join(directory, "missing-reader.wasm");
  try {
    const file = freezeApiWorker(
      path.resolve(import.meta.dirname, "../../.."),
      directory
    );
    assert.equal(path.dirname(file), directory);
    const error = await new Promise<NodeJS.ErrnoException>((resolve, reject) => {
      const worker = new Worker(file, { workerData: { reader } });
      worker.once("error", resolve);
      worker.once("exit", () => reject(Error("Worker ignored its reader")));
    });
    assert.equal(error.code, "ENOENT");
    assert.equal(error.path, reader);
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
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

test("a program that reaches its time limit is repeated once with a longer one", () => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "test262-limit-"));
  const started = path.join(directory, "started");
  const { command } = commands(directory, process.env);
  try {
    const slow = `[ -e "${started}" ] || { : > "${started}"; exec sleep 9; }; echo done`;
    const result = command("sh", ["-c", slow], undefined, 1000);
    assert.equal(result.stdout.toString(), "done\n");
    assert.throws(
      () => command("sleep", ["9"], undefined, 200),
      (error: NodeJS.ErrnoException) => error.code === "ETIMEDOUT"
    );
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
});
