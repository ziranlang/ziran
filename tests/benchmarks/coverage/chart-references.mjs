// Compare every eligible fixed-size MUI drawing with a fresh document per example.
import assert from "node:assert/strict";
import fs from "node:fs";
import { createHash } from "node:crypto";
import { references } from "../../coverage/components/run.ts";
import { launchBrowser, verifyReference } from "../../coverage/components/browser.ts";
import { chartBatches } from "../../coverage/components/x-charts.ts";
import { cases } from "../../coverage/x-charts/cases.ts";

const inventory = new URL("../../coverage/x-charts/inventory.json", import.meta.url);
verifyReference(JSON.parse(fs.readFileSync(inventory, "utf8")));
const batches = chartBatches(cases);
const probes = batches.flat();
assert.ok(probes.length > 0);
assert.equal(new Set(probes.map((p) => p.id)).size, probes.length);
const library = { entry: "charts/x-charts", package: "@mui/x-charts", cases };
const browser = await launchBrowser(process.env);
try {
  async function measure(groups) {
    const start = performance.now();
    const readings = await references(browser, probes, library, groups);
    const ms = Math.round(performance.now() - start);
    assert.equal(readings.size, probes.length);
    const observations = probes.map(({ id }) => [id, readings.get(id)]);
    const sha256 = createHash("sha256")
      .update(JSON.stringify(observations))
      .digest("hex");
    console.log({
      probes: probes.length,
      documents: groups.length || probes.length,
      ms,
      sha256
    });
    return { readings, ms };
  }
  const grouped = await measure(batches);
  const single = await measure([]);
  for (const { id } of probes) {
    assert.deepEqual(grouped.readings.get(id), single.readings.get(id), id);
  }
  console.log(
    "All observations matched. Speedup:",
    (single.ms / grouped.ms).toFixed(2)
  );
} finally {
  await browser.close();
}
