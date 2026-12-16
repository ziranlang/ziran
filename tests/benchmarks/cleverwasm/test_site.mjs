// Check the site's calculations against the saved Linux experiment, entirely offline.
import assert from "node:assert/strict";
import { readFileSync, mkdirSync } from "node:fs";
import { join, resolve } from "node:path";
import { chromium } from "playwright-core";

const site = resolve(import.meta.dirname, "../../../site");
const report = "assets/cleverwasm-benchmarks-linux.json";
const data = JSON.parse(readFileSync(join(site, report), "utf8"));
assert.equal(data.ziran.format, "ZX04");
const { workloads } = data;
for (const row of workloads) {
  if (row.unavailable) {
    assert.deepEqual(row.zx, []);
    assert.deepEqual(row.clever, []);
    assert.deepEqual(row.build, {});
  } else if (row.build.error) {
    assert.deepEqual(row.zx, []);
  } else {
    assert.match(row.build.image_sha256, /^[0-9a-f]{64}$/);
    assert.match(row.build.aot_sha256, /^[0-9a-f]{64}$/);
    assert.ok(row.build.compiled_bodies > 0);
  }
}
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

function geometricMean(values) {
  return Math.exp(
    values.reduce((sum, value) => sum + Math.log(value), 0) / values.length
  );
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
  assert.equal(await page.textContent("#suite"), "ZX04 AOT · cleverWASM JIT");
  assert.match(await page.textContent("#machine"), /ZX04 AOT/);
  assert.match(await page.textContent("#intro"), /ZX04 wins/);
  assert.match(await page.textContent("#clever-groups thead"), /ZX04 wins/);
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
          `${mean > 1 ? "cleverWASM" : "ZX04"} ${factor.toFixed(2)}× faster`
        );
      }
    }
    console.log(metric, ...table[0]);
  }
  // Every chart point has a real paired row; missing timings never become zeros.
  const matched = ratios(workloads, "p95").length;
  assert.equal(await page.locator("#workload-chart .workload-point").count(), matched);
  assert.match(
    await page.textContent("#chart-coverage"),
    new RegExp(`${matched} plotted of 162 selected`)
  );
  assert.match(
    await page.textContent("#chart-coverage"),
    /95 not remeasured.*2 unknown/
  );
  assert.equal(await page.locator("#aggregate-charts .bar").count(), 0);
  assert.match(await page.textContent(".ratio-reference"), /reference = 1×/);
  const mean = geometricMean(ratios(workloads, "p95"));
  const meanCard = page.locator('[data-statistic="Geometric mean"]');
  assert.ok(Math.abs(Number(await meanCard.getAttribute("data-ratio")) - mean) < 1e-8);
  assert.match(
    await meanCard.textContent(),
    new RegExp(`${(100 * (1 - 1 / mean)).toFixed(2)}% less ZX04 time needed`)
  );
  for (const view of ["latency", "ranked", "distribution"]) {
    await page.selectOption("#chart-view", view);
    assert.equal(
      await page.locator("#workload-chart .workload-point").count(),
      matched
    );
    assert.match(await page.textContent("#workload-chart"), /log scale/);
    const point = page.locator("#workload-chart .workload-point").first();
    const id = await point.getAttribute("data-workload");
    const description = await point.getAttribute("aria-label");
    await point.focus();
    assert.equal(await page.textContent("#chart-selection"), description);
    await point.press("Enter");
    const detail = page.locator(`#rows > details[data-workload="${id}"]`);
    assert.ok((await detail.getAttribute("open")) !== null);
    await detail.evaluate((node) => (node.open = false));
  }
  await page.fill("#workload-search", "no-such-measured-workload");
  assert.equal(await page.locator("#workload-chart .workload-point").count(), 0);
  assert.equal(await page.locator("#rows > details").count(), 0);
  await page.fill("#workload-search", "core");
  assert.equal(await page.locator("#rows > details").count(), 10);
  assert.equal(await page.locator("#workload-chart .workload-point").count(), 10);
  await page.fill("#workload-search", "");
  for (const scheme of ["light", "dark"]) {
    await page.emulateMedia({ colorScheme: scheme });
    await page.evaluate(
      (theme) => (document.documentElement.dataset.theme = theme),
      scheme
    );
    for (const width of [1280, 390, 320]) {
      await page.setViewportSize({ width, height: 800 });
      await page.waitForFunction(() => {
        const chart = document.querySelector("#workload-chart");
        return (
          Number(chart.querySelector("svg").viewBox.baseVal.width) <=
          chart.clientWidth + 1
        );
      });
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
      if (process.env.ZIRAN_BENCHMARK_SCREENSHOTS) {
        mkdirSync(process.env.ZIRAN_BENCHMARK_SCREENSHOTS, { recursive: true });
        for (const [name, selector] of [
          ["score", "#score"],
          ["explorer", ".workload-explorer"]
        ]) {
          await page.locator(selector).screenshot({
            path: join(
              process.env.ZIRAN_BENCHMARK_SCREENSHOTS,
              `${name}-${scheme}-${width}.png`
            )
          });
        }
      }
    }
  }
  await page.selectOption("#result", "error");
  const count = () => page.locator("#rows > details").count();
  assert.equal(await count(), workloads.length - ratios(workloads, "p95").length);
  assert.equal(await page.locator("#workload-chart .workload-point").count(), 0);
  assert.match(await page.textContent("#workload-chart"), /No paired measurements/);
  await page
    .locator("#group-results")
    .getByRole("button", { name: "core", exact: true })
    .click();
  assert.equal(await count(), 10);
  assert.equal(await page.inputValue("#group"), "core");
  const first = page.locator("#rows > details").first();
  await first.locator(":scope > summary").click();
  assert.match(await first.innerText(), /Expected i32 result/);
  assert.match(
    await first.innerText(),
    /ZX04 validation · [\d,]+ compiled entries in \d+ bodies · 0 interpreted/
  );
  await page.selectOption("#metric", "median");
  const followups = "assets/cleverwasm-followups.json";
  const medians = ratios(workloads, "median");
  assert.equal(medians.length, 65);
  assert.equal(
    await page.locator('#progress-runs [data-report="full"] strong').textContent(),
    `509.43× → ${geometricMean(medians).toFixed(2)}×`
  );
  assert.deepEqual(
    await page
      .locator('#progress-runs a:not([data-report="full"]) strong')
      .allTextContents(),
    ["254.56× → 92.25×", "338.09× → 286.80×", "176.06× → 164.04×", "655.39× → 399.64×"]
  );
  const extra = JSON.parse(readFileSync(join(site, followups), "utf8")).additional;
  const archive = JSON.parse(
    readFileSync(resolve(site, "../plans/zx04/suites/cleverwasm-expanded.json"), "utf8")
  );
  const changed = archive.workloads.filter(
    (row, i) => JSON.stringify(row) !== JSON.stringify(workloads[i])
  );
  assert.deepEqual(extra.workloads, changed);
  assert.equal(changed.length, 11);
  assert.ok(
    changed.every(
      (row) => workloads.find((r) => r.id === row.id)?.unavailable === "not_remeasured"
    )
  );
  await page.locator('#clever-progress a[href*="report=additional"]').click();
  await page
    .locator("#group-results tr")
    .first()
    .filter({ hasText: "11/11" })
    .waitFor();
  assert.equal(await page.inputValue("#report"), "additional");
  assert.equal(await page.getAttribute("#raw", "href"), followups);
  assert.equal(await count(), 11);
  for (const metric of ["p95", "median"]) {
    await page.selectOption("#metric", metric);
    const gap = geometricMean(ratios(changed, metric));
    assert.ok(Math.abs(Number(await meanCard.getAttribute("data-ratio")) - gap) < 1e-8);
    assert.equal(await page.locator("#workload-chart .workload-point").count(), 11);
    assert.equal(
      await page.locator('#progress-runs [data-report="full"] strong').textContent(),
      `${metric === "p95" ? "525.24" : "509.43"}× → ${geometricMean(ratios(workloads, metric)).toFixed(2)}×`
    );
  }
  await page.selectOption("#report", "baseline");
  await page
    .locator("#group-results tr")
    .first()
    .filter({ hasText: "509.43× faster" })
    .waitFor();
  assert.equal(await count(), 162);
  for (const [key, pairs, gap] of [
    ["core-only", 10, "92.25"],
    ["shared", 16, "286.80"],
    ["integer", 10, "164.04"],
    ["core", 21, "206.78"],
    ["views", 16, "338.09"],
    ["polybench", 3, "674.45"],
    ["float-calls", 6, "399.64"]
  ]) {
    const controlled = ["core-only", "shared", "integer", "float-calls"].includes(key);
    if (controlled) {
      await page.locator(`#progress-runs a[href*="report=${key}"]`).click();
    } else {
      await page.selectOption("#report", key);
    }
    const row = page.locator("#group-results tr").first();
    await row
      .filter({ hasText: `cleverWASM ${gap}× faster` })
      .waitFor({ timeout: 5000 });
    assert.equal(await row.locator("td").first().textContent(), `${pairs}/${pairs}`);
    assert.equal(await page.inputValue("#report"), key);
    assert.equal(await page.getAttribute("#raw", "href"), followups);
    assert.equal(await count(), pairs);
    await first.locator(":scope > summary").click();
    assert.equal((await first.innerText()).includes("Time ratio"), controlled);
    assert.ok(
      await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
      key
    );
    if (["polybench", "float-calls"].includes(key)) {
      const run = JSON.parse(readFileSync(join(site, followups), "utf8"))[key];
      const rows =
        run.workloads ??
        run.cases.map((r) => ({
          zx: r.ms.after.map((ms) => ({ ms })),
          clever: r.ms.clever.map((ms) => ({ ms }))
        }));
      await page.selectOption("#metric", "p95");
      const values = ratios(rows, "p95");
      const expected = Math.exp(
        values.reduce((s, n) => s + Math.log(n), 0) / values.length
      );
      await row
        .filter({ hasText: `cleverWASM ${expected.toFixed(2)}× faster` })
        .waitFor();
      await page.selectOption("#metric", "median");
    }
  }
  await page.selectOption("#platform", "android");
  await page.getByText(/Not supported on Android/).waitFor();
  assert.ok(await page.isHidden("#report-label"));
  assert.ok(await page.isHidden("#clever-progress"));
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
    [({ ziran }) => delete ziran.format, "Expected a verified ZX04 cleverWASM report"],
    [
      ({ ziran }) => (ziran.format = "ZX03"),
      "Expected a verified ZX04 cleverWASM report"
    ],
    [({ workloads: rows }) => rows.pop(), "Inconsistent current measurement counts"],
    [(data) => data.matched++, "Inconsistent current measurement counts"],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.profile_sha256,
      "Missing current measurement provenance"
    ],
    [
      ({ workloads: rows }) => (rows[1].id = rows[0].id),
      "Incomplete cleverWASM corpus"
    ],
    [
      ({ workloads: rows }) =>
        (rows.find((row) => row.unavailable).zx = rows.find((row) => row.zx.length).zx),
      "Unexpected samples or profile for unavailable workload"
    ],
    [
      ({ workloads: rows }) =>
        (rows.find((row) => row.zx.length).build.interpreted = 1),
      "Missing fully compiled ZX04 profile"
    ],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.compiled_bodies,
      "Missing fully compiled ZX04 profile"
    ],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.image_sha256,
      "Missing ZX04 artifact digest"
    ],
    [
      ({ workloads: rows }) =>
        (rows.find((row) => row.zx.length).build.aot_sha256 = ""),
      "Missing ZX04 artifact digest"
    ],
    [
      ({ workloads: rows }) => rows.find((row) => row.zx.length).zx.pop(),
      "Missing pairs"
    ],
    [
      ({ workloads: rows }) => rows.find((row) => row.zx[0]?.ms).zx[0].ms.pop(),
      "Invalid timing samples"
    ]
  ]) {
    const invalid = structuredClone(data);
    change(invalid);
    await page.route(`**/${report}`, (route) => route.fulfill({ json: invalid }), {
      times: 1
    });
    await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
    await page.locator("#status").filter({ hasText: reason }).waitFor();
    assert.ok(await page.isHidden("#results"));
    assert.ok(await page.isHidden("#score"));
  }
  for (const [change, reason] of [
    [(runs) => (runs.full_sha256 = ""), "different Linux report"],
    [(runs) => runs.additional.workloads.pop(), "Invalid additional measurement batch"],
    [
      (runs) => (runs.additional.workloads[0] = workloads[0]),
      "Invalid additional measurement"
    ],
    [(runs) => (runs.additional.ziran.runner = ""), "Invalid additional measurement"],
    [
      (runs) => (runs.additional.workloads[1].build.interpreted = 1),
      "Missing fully compiled ZX04 profile"
    ],
    [(runs) => runs.views.workloads.pop(), "Invalid views measurement batch"],
    [(runs) => (runs.core.workloads[0].sha256 = ""), "Mismatched input"],
    [(runs) => (runs.integer.cases[0].before.aot_sha256 = ""), "Mismatched control"],
    [
      (runs) => (runs.integer.cases[0].after.interpreted = 1),
      "Missing fully compiled ZX04 profile"
    ],
    [
      (runs) => runs["float-calls"].cases.pop(),
      "Invalid float-calls measurement batch"
    ],
    [(runs) => (runs["float-calls"].cases[0].args = [999]), "Mismatched input"],
    [
      (runs) => (runs["float-calls"].cases[0].before.interpreted = 1),
      "Missing fully compiled ZX04 profile"
    ],
    [(runs) => runs.polybench.workloads.pop(), "Invalid polybench measurement batch"]
  ]) {
    const invalid = JSON.parse(readFileSync(join(site, followups), "utf8"));
    change(invalid);
    await page.route(`**/${followups}`, (route) => route.fulfill({ json: invalid }), {
      times: 1
    });
    await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&report=integer");
    await page
      .locator("#status")
      .filter({ hasText: reason })
      .waitFor({ timeout: 5000 });
    for (const selector of ["#results", "#score", "#clever-progress"]) {
      assert.ok(await page.isHidden(selector));
    }
  }
  assert.deepEqual(errors, []);
  console.log(
    `Verified ${groups.size} groups, filters, layout, suite switching and report rejection`
  );
} finally {
  await browser.close();
}
