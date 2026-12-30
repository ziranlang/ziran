// Run with node --experimental-transform-types tests/compiler/private_helpers.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { decode } from "../../src/zx/format.ts";
import { schema } from "../../src/zx/opcodes.ts";
import * as reference from "./private_helpers.ts";

const root = fileURLToPath(new URL("../../", import.meta.url));
const work = mkdtempSync(join(tmpdir(), "private-leaves-"));
try {
  const image = join(work, "helpers.zx");
  execFileSync(
    join(root, "build/ziran-compile"),
    ["encode", join(root, "tests/compiler/private_helpers.ts"), "-o", image],
    { cwd: root }
  );
  const program = decode(readFileSync(image));
  const calls = new Set(
    schema
      .filter(([name]) => ["CALL", "DIRECT", "GLOBAL_GET"].includes(name))
      .map(([, id]) => id)
  );
  for (const name of ["same", "choose", "ordered", "nested"]) {
    const fn = program.functions.find(
      (f) => f.module === program.root && program.strings[f.name] === name
    );
    assert.ok(fn, name);
    assert.equal(
      fn.code.some(([op]) => calls.has(op)),
      name === "nested",
      `${name} ${JSON.stringify(fn.code)}`
    );
  }
  for (const [name, ...args] of [
    ["same", "a", "a"],
    ["same", 1, "1"],
    ["choose", 3, { x: 1 }],
    ["ordered", 1, 2],
    ["ordered", -3, 4],
    ["nested", 5],
    ["effects"],
    ["identity"]
  ]) {
    const actual = execFileSync(
      join(root, "build/ziran-run"),
      ["--call", name, JSON.stringify(args), image],
      { cwd: root, encoding: "utf8" }
    );
    assert.deepEqual(JSON.parse(actual), reference[name](...args), name);
  }
  console.log("PASS private helper calls, evaluation order, recursion and identity");
} finally {
  rmSync(work, { recursive: true, force: true });
}
