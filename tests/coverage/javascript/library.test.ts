import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import { libraryProbes } from "./library.ts";

test("only runtime fixtures with a JavaScript inventory entry are selected", () => {
  const probes = libraryProbes(Number.MAX_SAFE_INTEGER);
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const definitions = new Set(inventory.features.map(({ id }: { id: string }) => id));
  const ids = new Set<string>();
  assert.deepEqual(probes.rejections, []);
  assert.deepEqual(probes.contracts, []);
  for (const p of probes.programs) {
    assert.ok(
      p.feature.startsWith("library/") && definitions.has(p.feature),
      p.feature
    );
    assert.ok(!ids.has(p.id), p.id);
    assert.ok(!p.tsx && !p.dependency, p.id);
    ids.add(p.id);
  }
  assert.ok(new Set(probes.programs.map((p) => p.feature)).size >= 5496);
  assert.deepEqual(libraryProbes(2).programs, probes.programs.slice(0, 2));
});

test("exact selection separates library, console and Test262 cases", () => {
  const selected = new Set([
    "api/array-map",
    "api/run-HTMLDivElement",
    "api/run-HTMLLinkElement.relList",
    "api/run-StorageEventInit.oldValue",
    "api/run-HTMLDialogElement.requestClose",
    "api/run-CanvasImageData.putImageData",
    "console/log",
    "api/type-Array.map"
  ]);
  const probes = libraryProbes(1, selected);
  assert.deepEqual(
    probes.programs.map((p) => [p.id, Boolean(p.browser)]),
    [
      ["array-map", false],
      ["run-HTMLDivElement", true],
      ["run-HTMLLinkElement.relList", true],
      ["run-StorageEventInit.oldValue", true],
      ["run-HTMLDialogElement.requestClose", true],
      ["run-CanvasImageData.putImageData", true]
    ]
  );
  assert.deepEqual(libraryProbes(1, new Set(["test/fixture.js"])).programs, []);
});
