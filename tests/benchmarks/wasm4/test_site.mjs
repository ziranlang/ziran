import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync, mkdirSync } from "node:fs";
import { join, resolve } from "node:path";
import { chromium } from "playwright-core";

const site = resolve(import.meta.dirname, "../../../website/site");
const asset = "assets/wasm4-benchmarks.json";
const raw = readFileSync(join(site, asset));
const data = JSON.parse(raw);
const digest = (bytes) => createHash("sha256").update(bytes).digest("hex");
const ratios = (metric, rows = data.workloads) =>
  rows.map((row) => {
    const values = ["zx", "wasm4"].map((side) => {
      const samples = row[side].flatMap((batch) => batch.ms).sort((a, b) => a - b);
      assert.equal(samples.length, 20);
      return metric === "median" ? (samples[9] + samples[10]) / 2 : samples[18];
    });
    return values[0] / values[1];
  });
assert.equal(data.platform.execution, "browser");
assert.equal(data.workloads.length, 9);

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
    return route.fulfill({
      path: join(site, pathname === "/benchmarks" ? "benchmarks.html" : pathname)
    });
  });
  await page.goto("http://127.0.0.1/benchmarks?compare=wasm4&platform=web");
  await page.locator("#rows > details").first().waitFor();
  assert.equal(await page.getAttribute("#raw", "href"), asset);
  const downloaded = await page.evaluate(async () =>
    Array.from(
      new Uint8Array(
        await (await fetch(document.querySelector("#raw").href)).arrayBuffer()
      )
    )
  );
  assert.equal(digest(Buffer.from(downloaded)), digest(raw));
  for (const metric of ["median", "p95"]) {
    await page.selectOption("#metric", metric);
    const expected = ratios(metric);
    const mean = Math.exp(
      expected.reduce((sum, r) => sum + Math.log(r), 0) / expected.length
    );
    assert.ok(
      Math.abs(
        Number(
          await page
            .locator('[data-statistic="Geometric mean"]')
            .getAttribute("data-ratio")
        ) - mean
      ) < 1e-9
    );
    const plotted = await page
      .locator("#ratio-distribution [data-ratio]")
      .evaluateAll((nodes) =>
        nodes.map((node) => Number(node.getAttribute("data-ratio")))
      );
    assert.equal(plotted.length, 9);
    plotted.forEach((value, i) => assert.ok(Math.abs(value - expected[i]) < 1e-9));
    for (const view of ["latency", "ranked", "distribution"]) {
      await page.selectOption("#chart-view", view);
      assert.equal(await page.locator("#workload-chart .workload-point").count(), 9);
      const point = page.locator("#workload-chart .workload-point").first();
      const name = await point.getAttribute("data-workload");
      const description = await point.getAttribute("aria-label");
      await point.focus();
      assert.equal(await page.textContent("#chart-selection"), description);
      await point.press("Enter");
      assert.notEqual(
        await page
          .locator(`#rows > details[data-workload="${name}"]`)
          .getAttribute("open"),
        null
      );
    }
    console.log(
      metric,
      "9 verified chart ratios",
      Math.exp(expected.reduce((sum, r) => sum + Math.log(r), 0) / expected.length)
    );
  }
  await page.selectOption("#group", "Sprites");
  assert.equal(await page.locator("#rows > details").count(), 3);
  assert.equal(await page.locator("#workload-chart .workload-point").count(), 3);
  await page.selectOption("#group", "all");
  for (const scheme of ["light", "dark"]) {
    await page.emulateMedia({ colorScheme: scheme });
    await page.evaluate(
      (theme) => (document.documentElement.dataset.theme = theme),
      scheme
    );
    for (const width of [1280, 390, 320]) {
      await page.setViewportSize({ width, height: 800 });
      await page.waitForFunction(
        () =>
          document.querySelector("#workload-chart svg").viewBox.baseVal.width <=
          document.querySelector("#workload-chart").clientWidth + 1
      );
      assert.ok(
        await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
        `Overflow at ${scheme} ${width}`
      );
      if (process.env.ZIRAN_BENCHMARK_SCREENSHOTS) {
        mkdirSync(process.env.ZIRAN_BENCHMARK_SCREENSHOTS, { recursive: true });
        await page.locator("#score").screenshot({
          path: join(
            process.env.ZIRAN_BENCHMARK_SCREENSHOTS,
            `wasm4-${scheme}-${width}.png`
          )
        });
      }
    }
  }
  assert.deepEqual(errors, []);
  console.log(
    "Verified exact report download, both metrics, 3 chart views, keyboard selection, group filter and 6 layouts",
    digest(raw)
  );
} finally {
  await browser.close();
}
