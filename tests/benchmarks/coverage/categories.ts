import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { categoryCounts } from "../../coverage/scoring.ts";

type Feature = { category: string; status: string };

// Original report calculation, kept as the comparison and output oracle.
function scan(features: Feature[]) {
  return Object.fromEntries(
    [...new Set(features.map((f) => f.category))].map((category) => {
      const members = features.filter((f) => f.category === category);
      const tested = members.filter((f) => f.status !== "untested").length;
      return [
        category,
        {
          total: members.length,
          tested,
          passing: members.filter((f) => f.status === "pass").length,
          failing: members.filter((f) => f.status === "fail").length,
          untested: members.length - tested,
          tested_percent: Number(((100 * tested) / members.length).toFixed(2))
        }
      ];
    })
  );
}

for (const name of ["javascript", "java", "python", "pdf", "typescript"]) {
  const dir = path.resolve(import.meta.dirname, "../../../website/site/assets/coverage", name);
  const features: Feature[] = fs
    .readdirSync(dir)
    .filter((file) => /^features-\d+\.json$/.test(file))
    .sort((a, b) => a.localeCompare(b, "en", { numeric: true }))
    .flatMap((file) => JSON.parse(fs.readFileSync(path.join(dir, file), "utf8")));
  assert.ok(features.length, name);
  const reference = scan(features);
  const expected = JSON.stringify(reference);
  function measure(count: typeof scan) {
    const start = performance.now();
    const result = count(features);
    const elapsed = performance.now() - start;
    assert.equal(JSON.stringify(result), expected);
    return elapsed;
  }
  measure(categoryCounts);
  const before: number[] = [],
    after: number[] = [];
  for (let i = 0; i < 7; i++) {
    if (i % 2 === 0) {
      before.push(measure(scan));
    }
    after.push(measure(categoryCounts));
    if (i % 2 !== 0) {
      before.push(measure(scan));
    }
  }
  const median = (times: number[]) => times.sort((a, b) => a - b)[3];
  const a = median(before),
    b = median(after);
  console.log(
    `${name} ${features.length} features ${Object.keys(reference).length} groups ${a.toFixed(3)} ms -> ${b.toFixed(3)} ms ${(a / b).toFixed(2)}x`
  );
}
