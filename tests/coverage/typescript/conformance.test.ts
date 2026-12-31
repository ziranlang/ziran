import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { compareFixtures, selectFixtures } from "./conformance.ts";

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

test("report IDs select whole upstream projects and scripts in inventory order", () => {
  const cases = ["a", "b", "c"].map((name) => ({
    id: `tests/cases/conformance/${name}.ts`,
    source: "export {};"
  }));
  const project = {
    id: "tests/cases/conformance/jsx/project.tsx",
    files: { "dep.ts": "export const x = 1;", "main.tsx": 'import {x} from "./dep";' }
  };
  const ids = ["conformance/c.ts", "conformance/jsx/project.tsx", "conformance/a.ts"];
  assert.deepEqual(selectFixtures(cases, [project], ids), {
    cases: [cases[0], cases[2]],
    projects: [project]
  });
  assert.deepEqual(selectFixtures(cases, [project]), { cases, projects: [project] });
  assert.throws(
    () => selectFixtures(cases, [project], [...ids, "conformance/no.ts"]),
    /Unknown TypeScript conformance fixture: conformance\/no.ts/
  );
  assert.throws(() => selectFixtures(cases, [project], []), /Unknown TypeScript/);
});

test("conformance directories include descendants once and reject unmatched requests", () => {
  const cases = ["jsx/a", "jsx/nested/b", "jsxOther/c"].map((name) => ({
    id: `tests/cases/conformance/${name}.ts`,
    source: "export {};"
  }));
  const projects = [
    {
      id: "tests/cases/conformance/jsx/nested/project.tsx",
      files: { "child.ts": "export {};", "root.tsx": 'import "./child";' }
    }
  ];
  const pick = (...ids: string[]) => selectFixtures(cases, projects, ids);
  assert.deepEqual(pick("conformance/"), { cases, projects });
  assert.deepEqual(
    pick("conformance/jsx/", "conformance/jsx/nested/", "conformance/jsx/a.ts"),
    { cases: cases.slice(0, 2), projects }
  );
  for (const unknown of [
    "conformance/missing/",
    "conformance/jsx",
    "conformance/jsx/missing.ts"
  ]) {
    assert.throws(
      () => pick("conformance/", unknown),
      /Unknown TypeScript conformance fixture/
    );
  }
});
