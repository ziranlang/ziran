// Check the site's calculations against the saved Linux experiment, entirely offline.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync, mkdirSync } from "node:fs";
import { join, resolve } from "node:path";
import { chromium } from "playwright-core";

const site = resolve(import.meta.dirname, "../../../website/site");
const report = "assets/cleverwasm-benchmarks-linux.json";
const raw = readFileSync(
  process.argv[2] ? resolve(process.argv[2]) : join(site, report)
);
const data = JSON.parse(raw);
const archived =
  createHash("sha256").update(raw).digest("hex") ===
  "b70c448830c04cf0a94beddbc8f16a60f09ea382899e56696cbe42dd3c130cf5";
if (data._fixture) {
  console.log(data._fixture);
}
assert.equal(data.ziran.format, archived ? "ZX04" : "ZX01");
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

function unavailableWithSamples(data) {
  const rows = data.workloads;
  const measured = rows.find((row) => row.zx.length);
  assert.ok(measured, "The fixture needs a measured positive control");
  let unavailable = rows.find((row) => row.unavailable);
  if (!unavailable) {
    // A full recapture may have no unavailable row. Construct the negative
    // fixture explicitly, keeping aggregate counts consistent so the row's
    // forbidden samples are what the product validator must reject.
    unavailable = rows.find((row) => row !== measured);
    if (!unavailable.build.error) {
      data.matched--;
    }
    data.attempted--;
    data.unknown++;
    data.unpaired = rows.length - data.matched;
    unavailable.unavailable = "unknown";
    unavailable.previous_error = "Synthetic test interruption";
    delete unavailable.measured;
    unavailable.build = {};
    unavailable.clever = [];
  }
  unavailable.zx = structuredClone(measured.zx);
}

function timingFailure(data) {
  const row = data.workloads.find(
    (row) =>
      !row.unavailable &&
      !row.build.error &&
      [row.zx, row.clever].every(
        (batches) =>
          batches.length === 4 && batches.every((batch) => batch.ms?.length === 5)
      )
  );
  assert.ok(row, "The fixture needs a complete paired positive control");
  row.zx[0] = { error: "Process timeout" };
  data.matched--;
  data.unpaired++;
  return row;
}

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
    if (pathname === `/${report}`) {
      return route.fulfill({ body: raw, contentType: "application/json" });
    }
    const path = pathname === "/benchmarks" ? "benchmarks.html" : pathname;
    return route.fulfill({ path: join(site, path) });
  });
  await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
  await page.locator("#group-results tr").first().waitFor({ state: "attached" });
  await page.locator("#clever-groups summary").click();
  assert.equal(await page.getAttribute("#raw", "href"), report);
  assert.equal(
    await page.textContent("#suite"),
    archived ? "Archived ZX04 AOT · cleverWASM JIT" : "ZX01 AOT · cleverWASM JIT"
  );
  assert.match(await page.textContent("#machine"), archived ? /ZX04 AOT/ : /ZX01 AOT/);
  assert.match(await page.textContent("#intro"), /Ziran wins/);
  assert.match(await page.textContent("#clever-groups thead"), /Ziran wins/);
  for (const metric of ["median", "p95"]) {
    await page.selectOption("#metric", metric);
    const table = await page
      .locator("#group-results tr")
      .evaluateAll((rows) =>
        rows.map((row) => Array.from(row.cells, (cell) => cell.textContent))
      );
    assert.deepEqual(
      table.map(([group]) => group),
      [
        "All groups",
        ...Array.from(groups).filter(
          (key) =>
            ratios(
              workloads.filter((row) => row.group === key),
              metric
            ).length
        )
      ]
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
          `${mean > 1 ? "cleverWASM" : "Ziran"} ${factor.toFixed(2)}× faster`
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
    new RegExp(`${matched} workloads`)
  );
  assert.equal(await page.locator("#rows > details").count(), matched);
  assert.equal(await page.locator('#result option[value="error"]').count(), 0);
  assert.equal(
    await page.locator("#clever-unpaired li").count(),
    workloads.length - matched
  );
  assert.equal(await page.locator("#aggregate-charts .bar").count(), 0);
  assert.match(await page.textContent(".ratio-reference"), /reference = 1×/);
  const mean = geometricMean(ratios(workloads, "p95"));
  const meanCard = page.locator('[data-statistic="Geometric mean"]');
  assert.ok(Math.abs(Number(await meanCard.getAttribute("data-ratio")) - mean) < 1e-8);
  assert.match(
    await meanCard.textContent(),
    new RegExp(`${(100 * (1 - 1 / mean)).toFixed(2)}% less Ziran time needed`)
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
  const coreCount = ratios(
    workloads.filter((row) => row.group === "core"),
    "p95"
  ).length;
  assert.equal(await page.locator("#rows > details").count(), coreCount);
  assert.equal(
    await page.locator("#workload-chart .workload-point").count(),
    ratios(
      workloads.filter((row) => row.group === "core"),
      "p95"
    ).length
  );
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
  assert.equal(await page.locator('#result option[value="error"]').count(), 0);
  const count = () => page.locator("#rows > details").count();
  assert.equal(await count(), matched);
  await page
    .locator("#group-results")
    .getByRole("button", { name: "core", exact: true })
    .click();
  assert.equal(await count(), coreCount);
  assert.equal(await page.inputValue("#group"), "core");
  const first = page.locator("#rows > details").first();
  await first.locator(":scope > summary").click();
  assert.match(await first.innerText(), /Expected i32 result/);
  assert.match(
    await first.innerText(),
    /Ziran validation · [\d,]+ compiled entries in \d+ bodies · 0 interpreted/
  );
  await page.selectOption("#metric", "median");
  assert.equal(
    await page.locator("#clever-progress, #report-label, #report").count(),
    0
  );
  // Old experiment links open the current comparison and remove the retired selector.
  await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&report=integer");
  await page.locator("#group-results tr").first().waitFor({ state: "attached" });
  await page.locator("#clever-groups summary").click();
  assert.equal(new URL(page.url()).searchParams.has("report"), false);
  assert.equal(await page.getAttribute("#raw", "href"), report);
  assert.deepEqual(await page.locator("#platform option").allTextContents(), [
    "Desktop Linux"
  ]);
  assert.ok(await page.isHidden("#platform-label"));
  await page.selectOption("#framework", "love");
  await page.locator("#rows > details").first().waitFor();
  assert.ok(await page.isHidden("#clever-groups"));
  await page.selectOption("#platform", "windows");
  await page.locator("#platform-note").filter({ hasText: "Wine on Linux" }).waitFor();
  await page.locator("#rows > details").first().waitFor();
  assert.equal(
    await page.getAttribute("#raw", "href"),
    "assets/love-benchmarks-windows-wine.json"
  );
  assert.match(await page.textContent("#love-command"), /--wine/);
  await page.selectOption("#platform", "linux");
  await page.selectOption("#benchmark-kind", "applications");
  await page.locator("#application-results").waitFor();
  assert.ok(await page.isHidden("#clever-groups"));

  // A successful build can still have a failed timed pair. It is an actual
  // attempt with provenance, but must be excluded from every speed score.
  // Exercise current-format validation separately from the immutable archive.
  const current = structuredClone(data);
  current.ziran.format = "ZX01";
  const partial = structuredClone(current);
  const failedTiming = timingFailure(partial);
  assert.equal(partial.attempted, data.attempted);
  await page.route(`**/${report}`, (route) => route.fulfill({ json: partial }), {
    times: 1
  });
  await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
  await page.locator("#group-results tr").first().waitFor({ state: "attached" });
  await page.locator("#clever-groups summary").click();
  const partialMatched = ratios(partial.workloads, "median").length;
  assert.equal(partialMatched, data.matched - 1);
  assert.equal(
    await page
      .locator("#group-results tr")
      .first()
      .evaluate((row) => row.cells[1].textContent),
    `${partialMatched}/${workloads.length}`
  );
  assert.match(
    await page.textContent("#intro"),
    new RegExp(`${partial.unpaired} unpaired`)
  );
  assert.equal(
    await page.locator("#workload-chart .workload-point").count(),
    partialMatched
  );
  assert.equal(
    await page.locator(`#workload-chart [data-workload="${failedTiming.id}"]`).count(),
    0
  );
  assert.equal(await page.locator('#result option[value="error"]').count(), 0);
  assert.equal(
    await page.locator(`#rows > details[data-workload="${failedTiming.id}"]`).count(),
    0
  );
  assert.match(await page.textContent("#clever-unpaired"), /Process timeout/);
  await page.goto("http://127.0.0.1/benchmarks?compare=cleverwasm&platform=linux");
  await page.locator("#group-results tr").first().waitFor({ state: "attached" });
  await page.locator("#clever-groups summary").click();
  assert.equal(
    await page.locator("#workload-chart .workload-point").count(),
    data.matched
  );

  // A partial refresh or non-native run must never produce a speed claim.
  for (const [change, reason] of [
    [
      ({ ziran }) => (ziran.format = "ZX04"),
      "Expected a verified ZX01 cleverWASM report"
    ],
    [({ ziran }) => delete ziran.format, "Expected a verified ZX01 cleverWASM report"],
    [
      ({ ziran }) => (ziran.format = "ZX03"),
      "Expected a verified ZX01 cleverWASM report"
    ],
    [({ workloads: rows }) => rows.pop(), "Inconsistent current measurement counts"],
    [(data) => data.matched++, "Inconsistent current measurement counts"],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.profile_sha256,
      "Missing current measurement provenance"
    ],
    [
      (data) => delete timingFailure(data).build.profile_sha256,
      "Missing current measurement provenance"
    ],
    [
      ({ workloads: rows }) => (rows[1].id = rows[0].id),
      "Incomplete cleverWASM corpus"
    ],
    [unavailableWithSamples, "Unexpected samples or profile for unavailable workload"],
    [
      ({ workloads: rows }) =>
        (rows.find((row) => row.zx.length).build.interpreted = 1),
      "Missing fully compiled Ziran profile"
    ],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.compiled_bodies,
      "Missing fully compiled Ziran profile"
    ],
    [
      ({ workloads: rows }) =>
        delete rows.find((row) => row.zx.length).build.image_sha256,
      "Missing Ziran artifact digest"
    ],
    [
      ({ workloads: rows }) =>
        (rows.find((row) => row.zx.length).build.aot_sha256 = ""),
      "Missing Ziran artifact digest"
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
    const invalid = structuredClone(current);
    change(invalid);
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
