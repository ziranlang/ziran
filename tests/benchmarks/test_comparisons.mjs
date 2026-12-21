// Check every selectable pair against the measured source, offline.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve, join } from "node:path";
import { createHash } from "node:crypto";
import { chromium } from "playwright-core";

const root = resolve(import.meta.dirname, "../..");
const site = join(root, "site");
const index = JSON.parse(readFileSync(join(site, "assets/benchmark-platforms.json")));
const summary = JSON.parse(readFileSync(join(site, "assets/benchmark-pairs.json")));
const bytes = readFileSync(join(root, summary.source));
const capture = JSON.parse(bytes);
assert.equal(capture.capture_status, "verified");
assert.equal(createHash("sha256").update(bytes).digest("hex"), summary.sha256);
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  headless: true
});
try {
  const page = await browser.newPage();
  const errors = [];
  page.setDefaultTimeout(5000);
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("**/*", (route) => {
    const { pathname } = new URL(route.request().url());
    return route.fulfill({
      path: join(site, pathname === "/benchmarks" ? "benchmarks.html" : pathname)
    });
  });
  const url = "http://127.0.0.1/benchmarks";
  const choices = (sel) =>
    page.locator(`#${sel} option`).evaluateAll((nodes) => nodes.map((n) => n.value));
  const rows = () =>
    page
      .locator("#paired-table tbody tr")
      .evaluateAll((nodes) =>
        nodes.map((r) => Array.from(r.cells, (c) => c.textContent))
      );
  const noOverflow = async (width) => {
    await page.setViewportSize({ width, height: 900 });
    assert.ok(
      await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
      `overflow at ${width}px`
    );
  };
  await page.goto(url);
  await page.locator("#paired-table tbody tr").first().waitFor();
  assert.equal(await page.textContent("#paired-title"), "ZX01 vs Uxn");
  assert.ok(await page.isHidden("#comparison"));
  for (const width of [1280, 390, 320]) {
    await noOverflow(width);
    if (process.env.ZIRAN_BENCHMARK_SCREENSHOTS) {
      await page.screenshot({
        path: join(process.env.ZIRAN_BENCHMARK_SCREENSHOTS, `runtimes-${width}.png`)
      });
    }
  }
  const available = new Set(
    Object.values(capture.matrix).flatMap((row) =>
      Object.keys(row).filter(
        (k) =>
          k !== "zx01" && row[k].status === "verified" && row.zx01.status === "verified"
      )
    )
  );
  assert.deepEqual(new Set(await choices("framework")), available);
  let compared = 0;
  for (const other of await choices("framework")) {
    await page.selectOption("#framework", other);
    const matched = Object.values(capture.matrix).filter(
      (row) => row.zx01?.status === "verified" && row[other]?.status === "verified"
    );
    assert.ok(matched.length);
    for (const metric of await choices("pair-metric")) {
      await page.selectOption("#pair-metric", metric);
      const fixed = ["bytes", "gzip_9"].includes(metric);
      assert.equal(await page.isHidden("#statistic-label"), fixed);
      for (const stat of fixed ? ["median"] : ["median", "p95"]) {
        if (!fixed) {
          await page.selectOption("#statistic", stat);
        }
        const view = await rows();
        assert.equal(view.length, matched.length);
        matched.forEach((row, i) => {
          for (const [offset, key] of ["zx01", other].entries()) {
            const cell = row[key];
            const variant = metric === "startup_ns" ? "startup" : "workload";
            const field = metric === "startup_ns" ? "launch_exit_ns" : metric;
            const n = fixed
              ? cell.variants.workload.artifact[field]
              : cell.statistics[variant][field][stat];
            const expected = field.endsWith("_ns") ? Number((n / 1e6).toFixed(3)) : n;
            assert.equal(
              Number(view[i][1 + offset].replaceAll(",", "")),
              expected,
              `${key} ${metric} ${stat} ${i}`
            );
            compared++;
          }
        });
      }
    }
  }
  await page.goBack();
  await page.reload();
  await page.locator("#paired-table tbody tr").first().waitFor();
  assert.equal(
    await page.inputValue("#pair-metric"),
    new URL(page.url()).searchParams.get("measure")
  );
  await page.selectOption("#benchmark-kind", "workloads");
  await page.locator("#rows > details").first().waitFor();
  for (const id of await choices("framework")) {
    await page.selectOption("#framework", id);
    await page
      .locator(`#comparison[data-comparison="${id}"] #rows > details`)
      .first()
      .waitFor();
    const platforms = Object.entries(index.suites[id].platforms)
      .filter(
        ([, entry]) =>
          entry.status === "measured" ||
          entry.compatibility?.wine?.status === "measured"
      )
      .map(([key]) => key);
    assert.deepEqual(new Set(await choices("platform")), new Set(platforms));
    for (const platform of platforms) {
      if (platforms.length > 1) {
        await page.selectOption("#platform", platform);
      }
      await page.locator("#rows > details").first().waitFor();
      assert.ok(await page.isHidden("#paired"));
      const record = index.suites[id].platforms[platform];
      assert.equal(
        await page.getAttribute("#raw", "href"),
        record.report || record.compatibility.wine.report
      );
      for (const group of await choices("group")) {
        await page.selectOption("#group", group);
        for (const result of await choices("result")) {
          assert.notEqual(result, "error");
          await page.selectOption("#result", result);
          assert.ok(
            await page.locator("#rows > details").count(),
            `${id}/${platform}/${group}/${result}`
          );
        }
      }
    }
  }
  await page.selectOption("#benchmark-kind", "applications");
  await page.locator("#application-results").waitFor();
  const replayPath = "assets/shovey-replay-linux.json";
  const replay = JSON.parse(readFileSync(join(site, replayPath)));
  const game = JSON.parse(
    readFileSync(join(site, index.suites.shovey.platforms.linux.report))
  );
  const day = (date) =>
    new Date(date).toLocaleDateString("en-GB", {
      dateStyle: "medium",
      timeZone: "UTC"
    });
  assert.ok((await page.textContent("#platform-note")).includes(day(game.measured)));
  assert.ok(
    (await page.textContent("#replay-scope")).includes(day(replay.measured_date))
  );
  assert.equal(await page.getAttribute("#replay-raw", "href"), `/${replayPath}`);
  const replayValues = await page
    .locator("#replay-times tr")
    .evaluateAll((rows) =>
      rows.map((r) => [...r.cells].slice(1).map((cell) => Number(cell.textContent)))
    );
  assert.deepEqual(
    replayValues,
    replay.measurement.columns.map((column, i) =>
      ["candidate", "love"].map((side) => {
        const sorted = replay.rounds
          .map(
            (round) =>
              round.samples.find((sample) => sample.participant === side).cpu_ms[i]
          )
          .sort((a, b) => a - b);
        const mid = Math.floor(sorted.length / 2);
        const value =
          sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
        assert.equal(value, replay.summary.median_cpu_ms[side][column]);
        return Number(value.toFixed(3));
      })
    )
  );
  for (const theme of ["light", "dark"]) {
    await page.emulateMedia({ colorScheme: theme });
    await page.waitForFunction(
      (value) => document.documentElement.dataset.theme === value,
      theme
    );
    for (const width of [1280, 390, 320]) {
      await noOverflow(width);
      if (process.env.ZIRAN_BENCHMARK_SCREENSHOTS) {
        await page.screenshot({
          path: join(
            process.env.ZIRAN_BENCHMARK_SCREENSHOTS,
            `shovey-${theme}-${width}.png`
          )
        });
      }
    }
  }
  await page.selectOption("#application", "gui");
  await page.locator("#paired").waitFor();
  assert.equal(
    (await rows()).length,
    Object.values(summary.apps).reduce(
      (sum, app) => sum + Object.keys(app.rows).length,
      0
    )
  );
  assert.ok(await page.isHidden("#comparison"));
  assert.ok(await page.isHidden("#game-replay"));
  for (const width of [1280, 390, 320]) {
    await noOverflow(width);
  }
  const shovey = `${url}?compare=shovey&kind=applications#game-replay`;
  await page.goto(shovey);
  await page.locator("#game-replay").waitFor();
  assert.ok(await page.locator("#replay-link").isVisible());
  async function rejectReplay(change, reason) {
    const corrupt = structuredClone(replay);
    change(corrupt);
    await page.route(`**/${replayPath}`, (route) => route.fulfill({ json: corrupt }));
    await page.reload();
    await page
      .locator("#status")
      .filter({ hasText: `${reason} Shovey CPU replay` })
      .waitFor();
    assert.ok(await page.isHidden("#game-replay"));
    await page.unroute(`**/${replayPath}`);
  }
  await rejectReplay((data) => {
    data.status = "verified";
  }, "Invalid");
  await rejectReplay((data) => {
    data.environment.jit_active_verified = false;
  }, "Invalid");
  await rejectReplay((data) => {
    data.environment.stock_love_package = "11.4-1";
  }, "Invalid");
  await rejectReplay((data) => {
    data.rounds[0].samples[0].state_sha256 =
      data.replay.state_sha256.slice(0, 10) + "0".repeat(54);
  }, "Mismatched");
  await rejectReplay((data) => {
    const round = data.rounds[1];
    round.order.reverse();
    round.samples.reverse();
  }, "Mismatched");
  await rejectReplay((data) => {
    data.rounds.length = data.measurement.rounds = 3;
  }, "Mismatched");
  await rejectReplay((data) => {
    data.rounds.pop();
    data.measurement.rounds--;
  }, "Invalid");
  await page.goto(`${url}?compare=cleverwasm&platform=android`);
  await page.locator("#status").filter({ hasText: "No paired report" }).waitFor();
  assert.ok(await page.isHidden("#comparison"));
  assert.ok(!(await choices("platform")).includes("android"));
  await page.goto(`${url}?compare=love&platform=windows&execution=native`);
  await page
    .locator("#status")
    .filter({ hasText: "No paired report for this execution mode" })
    .waitFor();
  assert.ok(await page.isHidden("#comparison"));
  await page.selectOption("#platform", "linux");
  await page.locator("#rows > details").first().waitFor();
  assert.equal(
    await page.getAttribute("#raw", "href"),
    index.suites.love.platforms.linux.report
  );
  await page.goto(`${url}?compare=love&platform=windows&execution=wine`);
  await page.locator("#rows > details").first().waitFor();
  assert.match(await page.textContent("#platform-note"), /Wine on Linux/);
  await page.goto(`${url}?compare=uxn&metric=average`);
  await page
    .locator("#status")
    .filter({ hasText: "Unknown comparison statistic" })
    .waitFor();
  assert.ok(await page.isHidden("#paired"));
  assert.deepEqual(errors, []);
  console.log(
    `${compared} values matched across ${available.size} opponents. All visible platform, group and result options have paired measurements. Navigation and mobile layouts passed.`
  );
} finally {
  await browser.close();
}
