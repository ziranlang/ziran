// Reference-only preflight for synchronous Array tests. Only the normal
// coverage runner can freeze target inputs and produce a measurement.
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freezeWorker } from "../freeze.ts";
import { referenceEngine } from "../conformance/adapter.ts";
import { scriptBody, scriptHarness, type ScriptCase } from "../conformance/scripts.ts";
import { commands } from "./commands.ts";

const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
const { requireCommand } = commands(root, process.env);
const [group, option] = process.argv.slice(2);
assert.match(group, /^[a-z-]+$/);
const lines = fs
  .readFileSync(path.join(here, `array-${group}.txt`), "utf8")
  .trim()
  .split("\n");
const expected = new Map<string, number>();
for (const line of lines) {
  const match = /^(\S+) (\d+)$/.exec(line);
  assert.ok(match, line);
  const id = `test/built-ins/Array/prototype/${match[1]}.js`;
  assert.ok(!expected.has(id), id);
  expected.set(id, Number(match[2]));
}
const ids = [...expected.keys()];
if (option === "--ids") {
  console.log(ids.join(","));
  process.exit(0);
}
assert.equal(option, undefined);
const inventory = JSON.parse(
  fs.readFileSync(path.join(here, "inventory.json"), "utf8")
);
const pin = JSON.parse(
  fs.readFileSync(path.join(here, "../conformance/sources.json"), "utf8")
).test262;
assert.equal(inventory.sources[0].version, pin.revision);
assert.equal(inventory.sources[0].sha256, pin.archive);
const eligible = new Set(
  inventory.features
    .filter((f: { category: string }) => f.category === "built-ins/Array")
    .map((f: { id: string }) => f.id)
);
for (const id of ids) {
  assert.ok(eligible.has(id), id);
}
const node = referenceEngine("node", requireCommand);
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "array-reference-"));
try {
  const file = path.join(scratch, "sample.json");
  requireCommand(
    "python3",
    [path.join(here, "refresh.py"), "--sample", file, "--only"],
    JSON.stringify(ids),
    360000
  );
  const {
    cases,
    harness
  }: { cases: (ScriptCase & { id: string })[]; harness: Record<string, string> } =
    JSON.parse(fs.readFileSync(file, "utf8"));
  assert.deepEqual(cases.map((item) => item.id).sort(), ids.slice().sort());
  const worker = path.join(scratch, "reference.mjs");
  freezeWorker(root, path.join(here, "../conformance/execute.ts"), worker);
  let total = 0;
  for (const item of cases) {
    const { id, source, includes, strict, async, ...extra } = item;
    assert.deepEqual(extra, {}, id);
    assert.ok(!async, id);
    const input = includes
      ? {
          id,
          source: scriptBody(item),
          helpers: scriptHarness(harness, includes),
          strict,
          async
        }
      : { source, harness };
    const count = requireCommand(
      node,
      ["--max-old-space-size=192", worker, "reference"],
      JSON.stringify(input),
      5000
    ).trim();
    assert.equal(count, String(expected.get(id)), id);
    total += Number(count);
  }
  console.log(
    `Node ${pin.node} passed ${cases.length} ${group} files with ${total} counted assertions`
  );
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
