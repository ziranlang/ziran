// Focused inventory audit. Keep host observations separate from portable results.
import { deepStrictEqual, strictEqual } from "node:assert";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { three } from "./run.ts";

const inventory = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
);
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "three-inventory-"));
try {
  const observations = await three(inventory, scratch, process.env);
  for (const row of observations) {
    strictEqual(row.status, "pass", row.feature + " " + row.detail);
  }
  const portable = new Set(observations.map((row) => row.feature));
  const missing = inventory.features
    .map((item: { id: string }) => item.id)
    .filter((id: string) => !portable.has(id));
  console.log(`${portable.size} portable members passed on ZX and native`);
  const { webglMembers } = await import("./webgl.ts");
  deepStrictEqual([...webglMembers].sort(), missing.sort());
  const total = new Set([...portable, ...webglMembers]).size;
  strictEqual(total, inventory.features.length);
  console.log(
    `${webglMembers.length} additional WebGL2 members passed, ${total}/${inventory.features.length} combined`
  );
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
