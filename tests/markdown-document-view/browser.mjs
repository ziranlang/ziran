import assert from "node:assert/strict";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, url] = process.argv.slice(2);
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  headless: true
});
try {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(String(error)));
  await page.addInitScript(() => {
    globalThis.__markdownScriptRan = false;
  });
  await page.goto(url);
  await page.locator("#readme h1").waitFor();
  assert.equal(
    await page.locator("#readme h1").textContent(),
    "README document regression"
  );
  assert.equal(await page.locator("#readme ol ul ul").count(), 1);
  assert.equal(await page.locator("#readme ol").getAttribute("start"), "3");
  assert.equal(
    await page
      .locator("#readme ol")
      .evaluate((list) => getComputedStyle(list).listStyleType),
    "decimal"
  );
  assert(
    await page
      .locator("#readme ol ul")
      .first()
      .evaluate((list) => getComputedStyle(list).listStyleType !== "none"),
    "nested list markers enabled"
  );
  assert(
    await page
      .locator("#readme strong")
      .first()
      .evaluate((node) => Number(getComputedStyle(node).fontWeight) >= 600),
    "strong text visibly bold"
  );
  assert.equal(
    await page
      .locator("#readme em")
      .first()
      .evaluate((node) => getComputedStyle(node).fontStyle),
    "italic"
  );
  assert(
    await page
      .locator("#readme s, #readme del")
      .first()
      .evaluate((node) =>
        getComputedStyle(node).textDecorationLine.includes("line-through")
      ),
    "deleted text visibly struck through"
  );
  assert.equal(await page.locator("#readme input[type=checkbox]:checked").count(), 1);
  assert.equal(await page.locator("#readme th").count(), 2);
  assert.equal(await page.locator("#readme td").count(), 4);
  assert.equal(
    await page.locator("#readme a", { hasText: "Guide" }).getAttribute("href"),
    "https://ziran-lang.org/docs?mode=read&lang=en"
  );
  assert.equal(
    await page.locator("#readme a", { hasText: "relative" }).getAttribute("href"),
    "./docs/start.md#install"
  );
  assert.equal(
    await page.locator("#readme img").first().getAttribute("alt"),
    "Project mark"
  );
  assert(
    await page
      .locator("#readme img")
      .first()
      .evaluate((image) => image.complete && image.naturalWidth > 0),
    "packed image rendered"
  );
  const inactive = page.locator("#readme a").filter({ hasText: "Inactive " });
  assert.equal(await inactive.count(), 4);
  for (const anchor of await inactive.all()) {
    assert.equal(await anchor.getAttribute("href"), null);
  }
  assert.equal(await page.locator("#readme script").count(), 0);
  assert.equal(await page.evaluate(() => globalThis.__markdownScriptRan), false);
  assert.deepEqual(errors, []);
  for (const width of [393, 940]) {
    await page.setViewportSize({ width, height: 760 });
    assert(
      await page
        .locator("#readme input[type=checkbox]")
        .first()
        .evaluate((input) => {
          const text = document.createTreeWalker(
            input.parentElement,
            NodeFilter.SHOW_TEXT
          );
          let label;
          while (text.nextNode()) {
            if (text.currentNode.textContent.includes("Parser shared")) {
              label = text.currentNode;
            }
          }
          if (!label) {
            return false;
          }
          const range = document.createRange();
          range.selectNodeContents(label);
          const labelBox = range.getBoundingClientRect(),
            inputBox = input.getBoundingClientRect();
          return (
            Math.min(labelBox.bottom, inputBox.bottom) >
            Math.max(labelBox.top, inputBox.top)
          );
        }),
      `task checkbox and label share a line at ${width}px`
    );
    await page.screenshot({
      path: path.join(directory, `markdown-${width}.png`),
      fullPage: true
    });
    const heading = await page.locator("#readme h1").boundingBox();
    assert(
      heading && heading.width > 0 && heading.height > 0,
      `heading visible at ${width}px`
    );
  }
  console.log("PASS Markdown README browser semantics at 393px and 940px");
} finally {
  await browser.close();
}
