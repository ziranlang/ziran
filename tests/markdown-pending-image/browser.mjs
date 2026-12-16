import assert from "node:assert/strict";
import fs from "node:fs/promises";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, url] = process.argv.slice(2);
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  headless: true
});
try {
  const page = await browser.newPage({ viewport: { width: 640, height: 600 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(String(error)));
  await page.goto(url);
  await page.locator("#readme").waitFor();
  const stages = [];
  async function check(name, alts) {
    const document = page.locator("#readme");
    assert.deepEqual(
      await document
        .locator("img")
        .evaluateAll((images) => images.map((image) => image.alt)),
      alts
    );
    const prose = await document.textContent();
    for (const word of [
      "BEFORE pending images",
      "BETWEEN pending images",
      "AFTER pending images"
    ]) {
      assert(prose.includes(word), word);
    }
    await page.waitForFunction(() =>
      Array.from(document.querySelectorAll("#readme img")).every(
        (image) =>
          image.complete && image.naturalWidth === 48 && image.naturalHeight === 48
      )
    );
    stages.push({ name, alts });
    await page.screenshot({ path: path.join(directory, name + "-browser.png") });
    assert.deepEqual(errors, []);
  }
  await check("initial-pending", []);
  await page.locator("#first").click();
  await check("undefined-ready", ["First pending"]);
  await page.locator("#second").click();
  await check("both-ready", ["First pending", "Second pending"]);
  await page.locator("#reset").click();
  await check("reset-pending", []);
  await page.locator("#second").click();
  await check("null-ready", ["Second pending"]);
  await page.locator("#first").click();
  await check("both-ready-reversed", ["First pending", "Second pending"]);
  await fs.writeFile(
    path.join(directory, "browser-results.json"),
    JSON.stringify({ status: "passed", stages, errors }, null, 2) + "\n"
  );
  console.log("PASS browser pending images, independent resolution and retained prose");
} finally {
  await browser.close();
}
