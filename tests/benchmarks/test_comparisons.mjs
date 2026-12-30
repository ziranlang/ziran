// Check every selectable pair against the measured source, offline.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve, join } from "node:path";
import { createHash } from "node:crypto";
import { chromium } from "playwright-core";

const root = resolve(import.meta.dirname, "../..");
const site = join(root, "website/site");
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
      if (id !== "cleverwasm") {
        const report = JSON.parse(
          readFileSync(join(site, record.report || record.compatibility.wine.report))
        );
        assert.equal(
          await page.getAttribute(`#${id}-source`, "href"),
          `https://git.waozi.xyz/ziran/ziran/src/commit/${report.ziran.base}/tests/benchmarks/${id}`
        );
        if (id !== "react-native") {
          assert.equal(
            await page.getAttribute(`#${id}-module`, "href"),
            `https://git.waozi.xyz/ziran/${id}/src/commit/${report.module.base}`
          );
        }
        if (id === "wasm4") {
          const text = await page.textContent("#wasm4-execution");
          assert.ok(
            text.includes(
              `${report.execution.numeric_success.toLocaleString("en-US")} successful numeric entries`
            )
          );
        }
      }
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
  const game = JSON.parse(
    readFileSync(join(site, index.suites.shovey.platforms.linux.report))
  );
  const phases = JSON.parse(
    readFileSync(join(site, "assets/shovey-phases-linux.json"))
  );
  const median = (values) => [...values].sort((a, b) => a - b)[3];
  const actions = game.campaign_replay.levels.reduce(
    (sum, level) => sum + level.actions,
    0
  );
  for (const key of ["zx", "love"]) {
    const moves = median(phases.samples[key].map((row) => row[1]));
    assert.equal(
      await page.textContent(`#action-times .${key} strong`),
      `${((1000 * moves) / actions).toFixed(2)} µs`
    );
  }
  const day = (date) =>
    new Date(date).toLocaleDateString("en-GB", {
      dateStyle: "medium",
      timeZone: "UTC"
    });
  assert.ok((await page.textContent("#platform-note")).includes(day(game.measured)));
  assert.equal(
    await page.locator("#game-replay, #replay-link, #replay-raw").count(),
    0
  );
  const headline = page.locator("#game-result figure");
  assert.equal(await headline.count(), 2);
  assert.match(await headline.nth(0).textContent(), /Rendered game · Launch to exit/);
  assert.match(await headline.nth(1).textContent(), /176-board replay · No drawing/);
  assert.match(await page.textContent("#game-profile h2"), /Rendered game/);
  for (const [i, times] of [
    game.performance.median_us,
    Object.fromEntries(
      ["zx", "love"].map((side) => [
        side,
        median(game.campaign_replay.runs[side].map((run) => run.elapsed_us))
      ])
    )
  ].entries()) {
    const winner = times.zx < times.love ? "Ziran" : "LÖVE";
    const ratio = Math.max(times.zx, times.love) / Math.min(times.zx, times.love);
    assert.equal(
      await headline.nth(i).locator("b").textContent(),
      times.zx === times.love ? "Tie" : `${winner} ${ratio.toFixed(2)}× faster`
    );
    for (const side of ["zx", "love"]) {
      assert.equal(
        await headline.nth(i).locator(`.${side} strong`).textContent(),
        `${(times[side] / 1e6).toFixed(3)} s`
      );
    }
  }
  const details = await page.textContent("#machine");
  assert.ok(details.includes(`Shovey ${game.application.version}`));
  assert.ok(
    details.includes(
      game.inputs.game["ziran.local.toml"]
        ? "local package configuration"
        : "locked packages"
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
  assert.ok(await page.isVisible("#platform-label"));
  assert.deepEqual(await choices("platform"), ["linux"]);
  assert.deepEqual(await choices("application"), [
    "shovey",
    ...Object.keys(summary.apps),
    "gui"
  ]);
  assert.doesNotMatch(await page.textContent("#application"), /Linux|Web/);
  for (const [id, app] of Object.entries(summary.apps)) {
    await page.selectOption("#application", id);
    await page.locator("#paired").waitFor();
    assert.equal(await page.textContent("#paired-title"), app.title);
    assert.deepEqual(await choices("platform"), ["both", "linux", "web"]);
    for (const [i, platform] of ["linux", "web"].entries()) {
      await page.selectOption("#platform", platform);
      const view = await rows();
      assert.equal(view.length, Object.keys(app.rows).length);
      for (const [key, value, ...extra] of view) {
        assert.equal(extra.length, 0);
        assert.equal(
          value,
          app.rows[key][i].toLocaleString("en-US", { maximumFractionDigits: 3 })
        );
      }
      await page.reload();
      await page.locator("#paired").waitFor();
      assert.equal(await page.inputValue("#application"), id);
      assert.equal(await page.inputValue("#platform"), platform);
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
  for (const width of [1280, 390, 320]) {
    await noOverflow(width);
  }
  await page.goto(`${url}?compare=shovey&kind=applications&platform=web`);
  await page.locator("#status").filter({ hasText: "No paired report" }).waitFor();
  assert.ok(await page.isHidden("#comparison"));
  assert.equal(await page.inputValue("#platform"), "");
  await page.selectOption("#platform", "linux");
  await page.locator("#application-results").waitFor();
  assert.equal(await page.inputValue("#application"), "shovey");
  await page.goto(`${url}?compare=shovey&kind=applications#game-campaign`);
  await page.locator("#game-campaign").waitFor();
  assert.ok(await page.locator("#campaign-link").isVisible());
  assert.equal(await page.locator("#campaign-level option").count(), 176);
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
