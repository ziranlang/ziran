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
  const portable = observations.filter((row) => "zx" in row.backends);
  const graphics = observations.filter((row) => "webgl2" in row.backends);
  for (const row of portable) {
    deepStrictEqual(row.backends, { zx: "pass", native: "pass" });
  }
  for (const row of graphics) {
    deepStrictEqual(row.backends, { webgl2: "pass" });
  }
  strictEqual(graphics.length, 8);
  strictEqual(portable.length + graphics.length, observations.length);
  deepStrictEqual(
    observations.map((row) => row.feature).sort(),
    inventory.features.map((item: { id: string }) => item.id).sort()
  );
  console.log(`${portable.length} portable members passed on ZX and native`);
  console.log(
    `${graphics.length} additional WebGL2 members passed, ${observations.length}/${inventory.features.length} combined`
  );
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
