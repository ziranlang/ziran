// Run from the SDK root. An optional Git revision compares the previous script
// against exactly the same local HTML and evidence in the same browser.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { chromium } from "playwright-core";

const origin = "http://127.0.0.1";
const read = (url) => JSON.parse(readFileSync(`website/site${new URL(url, origin).pathname}`));
const { shards, ...manifest } = read("/assets/android-coverage.json");
const results = shards.results.flatMap(read);
const passed = results.filter((row) => row.backends && row.status === "pass");
const browser = await chromium.launch({
  executablePath: process.env.CHROME || "/usr/bin/chromium"
});

async function check(revision) {
  const page = await browser.newPage({ viewport: { width: 390, height: 844 } });
  const previous =
    revision && execFileSync("git", ["-C", "website", "show", `${revision}:site/assets/coverage.js`]);
  const requests = [];
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("**/*", (route) => {
    const url = new URL(route.request().url());
    if (url.origin !== origin) {
      return route.abort();
    }
    if (previous && url.pathname === "/assets/coverage.js") {
      return route.fulfill({ body: previous, contentType: "text/javascript" });
    }
    if (url.pathname.startsWith("/assets/coverage/android/")) {
      requests.push(url.pathname + url.search);
    }
    return route.fulfill({ path: `website/site${url.pathname}` });
  });
  await page.goto(`${origin}/coverage/android.html?outcome=pass#android-features`);
  const rows = page.locator("#android-table tbody tr");
  await rows.first().waitFor({ state: "attached" });
  const count = page.locator("#android-count");
  const label = `${passed.length.toLocaleString("en-US")} cases · ${passed.length} / ${results.length} features`;
  assert.equal(await count.textContent(), `${label} · Showing 1–100`);
  assert.deepEqual(
    requests.toSorted(),
    (revision ? Object.values(shards).flat() : shards.results).toSorted()
  );
  const turns = await page.evaluate(async () => {
    const [back, next] = document.querySelectorAll(
      'button[aria-controls="android-table"]'
    );
    const turns = [];
    const table = document.querySelector("#android-table");
    const list = table.closest(".coverage-list");
    for (let i = 0; i < 22; i++) {
      list.scrollTop = 200;
      await new Promise(requestAnimationFrame);
      const start = performance.now();
      (i % 2 ? back : next).click();
      const ms = performance.now() - start;
      const top = list.scrollTop;
      const layout = performance.now() - start;
      const ids = Array.from(
        document.querySelectorAll("#android-table tbody tr"),
        (row) => row.dataset.feature
      );
      turns.push({ ms, layout, top, ids });
    }
    return turns;
  });
  for (const [i, turn] of turns.entries()) {
    assert.equal(turn.top, 0);
    const start = i % 2 ? 0 : 100;
    assert.deepEqual(
      turn.ids,
      passed.slice(start, start + 100).map((row) => row.id)
    );
  }
  function median(key) {
    const times = turns
      .slice(2)
      .map((turn) => turn[key])
      .sort((a, b) => a - b);
    return (times[9] + times[10]) / 2;
  }
  console.log(
    `${revision ?? "current"} ${requests.length} browsing shards, median page turn ${median("ms").toFixed(2)} ms handler, ${median("layout").toFixed(2)} ms including layout`
  );
  if (!revision) {
    await page.locator("#android-state").selectOption("untested");
    assert.equal(await rows.count(), 0);
    assert.equal(await page.locator("#android-empty").isVisible(), true);
    await page.locator("#android-reset").click();
    assert.equal(new URL(page.url()).search, "");
    assert.equal(await rows.first().getAttribute("data-feature"), results[0].id);
    await page.locator("#android-query").fill(passed[0].id);
    assert.equal(await rows.first().getAttribute("data-feature"), passed[0].id);
    await page.getByText("Reproduce / source hashes", { exact: true }).click();
    const [download] = await Promise.all([
      page.waitForEvent("download"),
      page.locator("#android-download").click()
    ]);
    const report = JSON.parse(readFileSync(await download.path()));
    assert.deepEqual(requests.toSorted(), Object.values(shards).flat().toSorted());
    for (const [key, urls] of Object.entries(shards)) {
      assert.deepEqual(report[key], key === "results" ? results : urls.flatMap(read));
      delete report[key];
    }
    assert.deepEqual(report, manifest);
    await page.setViewportSize({ width: 1280, height: 800 });
    await page.goto(
      `${origin}/coverage/typescript.html?kind=runtime#typescript-features`
    );
    await page
      .locator("#typescript-table tbody tr")
      .first()
      .waitFor({ state: "attached" });
    assert.equal(await page.locator("#typescript-kind").inputValue(), "runtime");
    await page.locator("#typescript-kind").selectOption("none");
    await page.locator("#typescript-outcome").selectOption("reference:pass");
    assert.equal(await page.locator("#typescript-table tbody tr").count(), 0);
    await page.locator("#typescript-reset").click();
    assert.equal(await page.locator("#typescript-table tbody tr").count(), 100);
  }
  assert.deepEqual(errors, []);
  await page.close();
  return median("layout");
}

try {
  const before = process.argv[2] && (await check(process.argv[2]));
  const after = await check();
  if (before) {
    console.log(`${(before / after).toFixed(2)}× faster`);
  }
} finally {
  await browser.close();
}
