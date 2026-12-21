import assert from "node:assert/strict";
import test from "node:test";
import { backendCounts, executionCounts, featureStatus } from "./scoring.ts";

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
