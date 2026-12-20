import assert from "node:assert/strict";
import test from "node:test";
import { backendCounts } from "./scoring.ts";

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
