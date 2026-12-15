// Check the site's calculations against the saved Linux experiment, entirely offline.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { chromium } from "playwright-core";

const site = resolve(import.meta.dirname, "../../../site");
const report = "assets/cleverwasm-benchmarks-linux.json";
const data = JSON.parse(readFileSync(join(site, report), "utf8"));
const { workloads } = data;
const groups = new Set(workloads.map((row) => row.group));

function ratios(rows, metric) {
  const values = [];
  for (const row of rows) {
    const times = [row.zx, row.clever].map((batches) =>
      batches.flatMap((batch) => batch.ms ?? []).sort((a, b) => a - b)
    );
    if (times.every((samples) => samples.length === 20)) {
      const [zx, clever] = times.map((samples) =>
        metric === "median" ? (samples[9] + samples[10]) / 2 : samples[18]
      );
      values.push(zx / clever);
    }
  }
  return values;
}

const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  headless: true
});
try {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("**/*", (route) => {
    const { pathname } = new URL(route.request().url());
    const path = pathname === "/benchmarks" ? "benchmarks.html" : pathname;
    return route.fulfill({ path: join(site, path) });
  });
  await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
  await page.locator("#group-results tr").first().waitFor();
  assert.equal(await page.getAttribute("#raw", "href"), report);
  for (const metric of ["median", "p95"]) {
    await page.selectOption("#metric", metric);
    const table = await page
      .locator("#group-results tr")
      .evaluateAll((rows) =>
        rows.map((row) => Array.from(row.cells, (cell) => cell.textContent))
      );
    assert.deepEqual(
      table.map(([group]) => group),
      ["All groups", ...groups]
    );
    for (const [group, matched, zx, clever, verdict] of table) {
      const rows =
        group === "All groups"
          ? workloads
          : workloads.filter((row) => row.group === group);
      const values = ratios(rows, metric);
      assert.equal(matched, `${values.length}/${rows.length}`);
      if (!values.length) {
        assert.equal(verdict, "Unpaired");
        continue;
      }
      assert.equal(Number(zx), values.filter((value) => value < 1).length);
      assert.equal(Number(clever), values.filter((value) => value > 1).length);
      const mean = values.reduce(
        (product, value) => product * value ** (1 / values.length),
        1
      );
      const factor = Math.max(mean, 1 / mean);
      if (factor >= 1.005) {
        assert.equal(
          verdict,
          `${mean > 1 ? "cleverWASM" : "ZX"} ${factor.toFixed(2)}× faster`
        );
      }
    }
    console.log(metric, ...table[0]);
  }
  for (const width of [1280, 390, 320]) {
    await page.setViewportSize({ width, height: 800 });
    assert.ok(
      await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
      `Overflow at ${width}`
    );
    assert.ok(
      await page
        .locator("#clever-groups .table-wrap")
        .evaluate((el) => el.scrollWidth <= el.clientWidth),
      `Table overflow at ${width}`
    );
  }
  await page.selectOption("#result", "error");
  const count = () => page.locator("#rows > details").count();
  assert.equal(await count(), workloads.length - ratios(workloads, "p95").length);
  await page
    .locator("#group-results")
    .getByRole("button", { name: "core", exact: true })
    .click();
  assert.equal(await count(), 10);
  assert.equal(await page.inputValue("#group"), "core");
  const first = page.locator("#rows > details").first();
  await first.locator(":scope > summary").click();
  assert.match(await first.innerText(), /Expected i32 result/);
  await page.selectOption("#platform", "android");
  await page.getByText(/Not supported on Android/).waitFor();
  assert.ok(await page.isHidden("#clever-groups"));
  await page.selectOption("#platform", "linux");
  await page.locator("#clever-groups").waitFor();
  await page.selectOption("#framework", "love");
  await page.locator("#rows > details").first().waitFor();
  assert.ok(await page.isHidden("#clever-groups"));
  await page.selectOption("#benchmark-kind", "applications");
  await page.locator("#application-results").waitFor();
  assert.ok(await page.isHidden("#clever-groups"));

  // A partial refresh or non-native run must never produce a speed claim.
  for (const [change, reason] of [
    [(rows) => rows.pop(), "Incomplete cleverWASM corpus"],
    [(rows) => (rows[1].id = rows[0].id), "Incomplete cleverWASM corpus"],
    [
      (rows) => (rows.find((row) => row.zx.length).build.interpreted = 1),
      "Missing fully compiled ZX03 profile"
    ],
    [(rows) => rows.find((row) => row.zx.length).zx.pop(), "Missing pairs"]
  ]) {
    const invalid = structuredClone(data);
    change(invalid.workloads);
    await page.route(`**/${report}`, (route) => route.fulfill({ json: invalid }), {
      times: 1
    });
    await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
    await page.locator("#status").filter({ hasText: reason }).waitFor();
    assert.ok(await page.isHidden("#results"));
    assert.ok(await page.isHidden("#score"));
  }
  assert.deepEqual(errors, []);
  console.log(
    `Verified ${groups.size} groups, filters, layout, suite switching and report rejection`
  );
} finally {
  await browser.close();
}
