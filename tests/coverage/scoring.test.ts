import assert from "node:assert/strict";
import test from "node:test";
import {
  backendCounts,
  categoryCounts,
  compareExpected,
  executionCounts,
  featureStatus,
  silentBackends
} from "./scoring.ts";

test("only observed backend passes receive passing credit", () => {
  const results = ["pass", "fail", "unresolved", "skip", "unknown", ""].map(
    (status) => ({ backends: { zx: status } })
  );
  assert.deepEqual(backendCounts([...results, {}]).zx, {
    passed: 1,
    failed: 1,
    unresolved: 4
  });
});

test("matching rejection is separate from successful execution", () => {
  const counts = backendCounts([
    { backends: { reference: "reject", ziran: "reject" } },
    { backends: { reference: "reject", ziran: "fail" } }
  ]);
  assert.deepEqual(counts.reference, { passed: 0, failed: 0, rejected: 2 });
  assert.deepEqual(counts.ziran, { passed: 0, failed: 1, rejected: 1 });
});

test("compiler and native build errors do not inflate runner attempts", () => {
  const counts = executionCounts([
    { backends: { compiler: "fail" } },
    { backends: { zx: "pass", portable: "fail", nativeBuild: "fail" } },
    { backends: { zx: "unresolved", portable: "unresolved", native: "unresolved" } }
  ]);
  assert.deepEqual(counts.native, {
    attempted: 1,
    notRun: 2,
    passed: 0,
    failed: 0,
    unresolved: 1
  });
  assert.deepEqual(counts.zx, {
    attempted: 2,
    notRun: 1,
    passed: 1,
    failed: 0,
    unresolved: 1
  });
  assert.equal(counts.portable.failed, 1);
});

test("only direct execution earns runtime API credit", () => {
  const check = { status: "pass", backends: { reference: "pass", ziran: "pass" } };
  const execution = { status: "pass", backends: { zx: "pass" } };
  const id = "library/console.log";
  assert.equal(featureStatus("javascript", id, []), "untested");
  assert.equal(featureStatus("typescript", id, [check]), "untested");
  assert.equal(featureStatus("typescript", "syntax/Identifier", [check]), "pass");
  assert.equal(featureStatus("typescript", id, [check, execution]), "pass");
  assert.equal(
    featureStatus("javascript", id, [execution, { status: "unresolved" }]),
    "untested"
  );
  assert.equal(
    featureStatus("javascript", id, [execution, { status: "fail" }]),
    "fail"
  );
});

test("a program that never passed is named with its first error", () => {
  const failed = {
    status: "fail",
    backends: { "py-zx": "pass", "ts-zx": "fail" },
    detail: "ts-zx: probe.ts:5:1: TS18046: unknown\nsecond line"
  };
  const passed = { status: "pass", backends: { "py-zx": "pass", "ts-zx": "pass" } };
  assert.deepEqual(silentBackends([failed, failed]), [
    "NO RESULT from ts-zx: all 2 cases fail. First error: probe.ts:5:1: TS18046: unknown"
  ]);
  assert.deepEqual(silentBackends([failed, passed]), []);
  assert.deepEqual(silentBackends([]), []);
});

test("an unsupported case is a result, a suite without any result is not", () => {
  const rejected = { status: "fail", backends: { compile: "fail" }, detail: "no" };
  assert.deepEqual(
    silentBackends([rejected, { status: "pass", backends: { zx: "pass" } }]),
    []
  );
  assert.deepEqual(silentBackends([rejected]), [
    "NO RESULT from any program: all 1 cases fail. First error: no"
  ]);
});

test("only new failures and missing passes count against a run", () => {
  const row = (id: string, zx: string, native = "pass") => ({
    id,
    status: zx === "pass" && native === "pass" ? "pass" : "fail",
    backends: { zx, native }
  });
  const expected = { passes: 2, backends: { zx: 2, native: 3 }, known: ["c zx"] };
  const same = [row("a", "pass"), row("b", "pass"), row("c", "fail")];
  const none = { worse: [], better: [], fewer: [] };
  assert.deepEqual(compareExpected(same, expected, true), none);
  assert.deepEqual(compareExpected([...same, row("d", "pass")], expected, true), none);
  assert.deepEqual(compareExpected([row("c", "fail", "fail")], expected, false), {
    ...none,
    worse: ["c native"]
  });
  assert.deepEqual(compareExpected([row("c", "pass")], expected, false), {
    ...none,
    better: ["c zx"]
  });
  assert.deepEqual(compareExpected([row("a", "pass")], expected, false), none);
  assert.deepEqual(compareExpected(same.slice(1), expected, true).fewer, [
    "1 passes, expected 2",
    "zx: 1 passes, expected 2",
    "native: 2 passes, expected 3"
  ]);
  assert.deepEqual(compareExpected(same, undefined, true).worse, ["c zx"]);
});

test("category counts preserve first appearance, literal keys and rounded percentages", () => {
  assert.deepEqual(categoryCounts([]), {});
  const groups = categoryCounts([
    { category: "constructor", status: "fail" },
    { category: "__proto__", status: "untested" },
    { category: "constructor", status: "pass" },
    { category: "constructor", status: "untested" }
  ]);
  assert.deepEqual(Object.keys(groups), ["constructor", "__proto__"]);
  assert.deepEqual(groups, {
    constructor: {
      total: 3,
      tested: 2,
      passing: 1,
      failing: 1,
      untested: 1,
      tested_percent: 66.67
    },
    ["__proto__"]: {
      total: 1,
      tested: 0,
      passing: 0,
      failing: 0,
      untested: 1,
      tested_percent: 0
    }
  });
});
