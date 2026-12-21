import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync, existsSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { createServer } from "node:http";
import { chromium } from "playwright-core";

assert.ok(process.argv[2], "Supply the verified capture evidence directory");
const evidence = resolve(process.argv[2]);
const site = resolve(import.meta.dirname, "../../../../site");
const canonical = process.env.SHOVEY_CANONICAL_ASSETS === "1";
const live = process.env.SHOVEY_LIVE === "1";
assert.ok(!(live && canonical), "Select either local canonical files or the live site");
const target = live ? "live" : canonical ? "canonical" : "staged";
const digest = (bytes) => createHash("sha256").update(bytes).digest("hex");
const raw = readFileSync(join(evidence, "shovey-benchmarks-linux.json"));
const phaseRaw = readFileSync(join(evidence, "shovey-phases-linux.json"));
const replayRaw = readFileSync(join(site, "assets/shovey-replay-linux.json"));
const data = JSON.parse(raw);
const phases = JSON.parse(phaseRaw);
assert.equal(phases.report_sha256, digest(raw));
if (canonical) {
  assert.equal(
    digest(readFileSync(join(site, "assets/shovey-benchmarks-linux.json"))),
    digest(raw)
  );
  assert.equal(
    digest(readFileSync(join(site, "assets/shovey-phases-linux.json"))),
    digest(phaseRaw)
  );
}
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true
});
const server = createServer((request, response) => {
  let name = decodeURIComponent(
    new URL(request.url, "http://127.0.0.1").pathname
  ).replace(/^\//, "");
  if (name === "benchmarks") {
    name = "benchmarks.html";
  }
  let path = resolve(site, name);
  if (
    !canonical &&
    ["assets/shovey-benchmarks-linux.json", "assets/shovey-phases-linux.json"].includes(
      name
    )
  ) {
    path = join(evidence, name.split("/").at(-1));
  }
  if (
    (!path.startsWith(site + "/") && !path.startsWith(evidence + "/")) ||
    !existsSync(path)
  ) {
    response.writeHead(404).end("Not found");
    return;
  }
  const type = path.endsWith(".json")
    ? "application/json"
    : path.endsWith(".js")
      ? "text/javascript"
      : path.endsWith(".css")
        ? "text/css"
        : path.endsWith(".html")
          ? "text/html"
          : "application/octet-stream";
  response.writeHead(200, { "Content-Type": type });
  response.end(readFileSync(path));
});
if (!live) {
  await new Promise((done) => server.listen(0, "127.0.0.1", done));
}
const origin = live
  ? "https://ziran-lang.org"
  : `http://127.0.0.1:${server.address().port}`;
const url = `${origin}/benchmarks?compare=shovey&kind=applications`;
const errors = [];
const checks = [];
try {
  const page = await browser.newPage({ acceptDownloads: true });
  page.on("pageerror", (e) => errors.push(e.message));
  await page.route("**/*", (route) =>
    new URL(route.request().url()).origin === origin ? route.continue() : route.abort()
  );
  const response = await page.goto(url);
  assert.ok(response?.ok(), `Benchmark page returned HTTP ${response?.status()}`);
  assert.equal(new URL(page.url()).origin, origin);
  await page.waitForFunction(() => {
    const status = document.querySelector("#status");
    return (
      document.querySelector("#application-metrics > details") !== null ||
      status?.textContent.includes("Could not display")
    );
  });
  assert.ok(
    await page.locator("#status").isHidden(),
    await page.textContent("#status")
  );
  assert.equal(await page.locator("#current-phase-times tr").count(), 16);
  assert.equal(await page.locator("#application-metrics > details").count(), 26);
  assert.equal(await page.locator("#game-profile .pairs button").count(), 7);
  assert.equal(await page.locator("#campaign-level option").count(), 176);
  assert.equal(await page.locator("#replay-times tr").count(), 5);
  assert.ok(await page.isVisible("#game-replay"));
  const replay = JSON.parse(replayRaw);
  const times = await page
    .locator("#replay-times tr")
    .evaluateAll((rows) =>
      rows.map((row) => [...row.cells].slice(1).map((cell) => cell.textContent))
    );
  assert.deepEqual(
    times,
    replay.measurement.columns.map((phase) =>
      ["candidate", "love"].map((side) =>
        replay.summary.median_cpu_ms[side][phase].toFixed(3)
      )
    )
  );
  assert.match(await page.textContent("#replay-scope"), /25,792 actions/);
  assert.match(await page.textContent("#game-result"), /Game logic · 176 boards/);
  assert.equal(
    await page.locator("#application-metrics th.zx").first().textContent(),
    "Ziran"
  );
  const format = data.artifacts.zx.image.format;
  assert.ok((await page.textContent("#platform-note")).includes(`${format} AOT`));
  assert.equal(
    (await page.textContent("#suite")).includes("Archived"),
    format !== "ZX01"
  );
  assert.match(
    await page.textContent("#game-result"),
    new RegExp(
      `${Math.max(data.performance.speedup, 1 / data.performance.speedup).toFixed(2)}×`
    )
  );
  assert.doesNotMatch(await page.textContent("#game-result"), /2× target/);
  const median = (values) => [...values].sort((a, b) => a - b)[3];
  const costs = await page.textContent("#rendered-costs");
  for (const side of ["zx", "love"]) {
    const runs = data.scenarios[0].runs[side];
    const json = runs.map(
      ({ startup }) => startup.parts_ms.json + startup.parts_ms.atlasJson
    );
    const solve = runs.map((run) => run.solve_ms);
    for (const values of [json, solve]) {
      assert.ok(costs.includes(`${median(values).toFixed(3)} ms`));
    }
  }
  const table = await page
    .locator("#current-phase-times tr")
    .evaluateAll((rows) =>
      rows
        .slice(0, 2)
        .map((row) => [...row.cells].slice(1).map((cell) => Number(cell.textContent)))
    );
  for (const [i, side] of ["zx", "love"].entries()) {
    assert.deepEqual(
      table[i],
      phases.columns.map((_, j) =>
        Number(median(phases.samples[side].map((row) => row[j])).toFixed(3))
      )
    );
  }
  for (let i = 0; i < 7; i++) {
    await page.locator("#game-profile .pairs button").nth(i).focus();
    assert.match(
      await page.textContent("#game-profile .pair-note"),
      new RegExp(`Run ${i + 1}`)
    );
  }
  assert.ok(await page.isHidden("#paired"));
  assert.equal(await page.locator("#gui-benchmarks, #game-history").count(), 0);
  for (const width of [1440, 390, 320]) {
    await page.setViewportSize({ width, height: 900 });
    assert.ok(
      await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
      `page overflow ${width}`
    );
    checks.push({ width, pairs: 7, metrics: 26, levels: 176, phaseRows: 16 });
  }
  for (const [selector, bytes, name] of [
    ["#raw", raw, "scored"],
    ["#phase-raw", phaseRaw, "phases"],
    ["#replay-raw", replayRaw, "replay"]
  ]) {
    if (selector === "#phase-raw") {
      await page.locator("#phase-comparison").evaluate((el) => (el.open = true));
    }
    const wait = page.waitForEvent("download");
    await page.locator(selector).click();
    const download = await wait;
    const output = join(evidence, `download-${name}.json`);
    await download.saveAs(output);
    assert.equal(digest(readFileSync(output)), digest(bytes));
  }
  assert.deepEqual(errors, []);
  writeFileSync(
    join(evidence, `browser-${target}.json`),
    JSON.stringify(
      {
        passed: true,
        target,
        url,
        checked: new Date().toISOString(),
        published: live,
        report_sha256: digest(raw),
        phases_sha256: digest(phaseRaw),
        replay_sha256: digest(replayRaw),
        checks,
        downloads: true,
        errors
      },
      null,
      2
    ) + "\n"
  );
} finally {
  await browser.close();
  if (server.listening) {
    await new Promise((done) => server.close(done));
  }
}
