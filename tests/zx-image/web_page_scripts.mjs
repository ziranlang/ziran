// Opens a compiled page. Its scripts must print exactly the lines given, in
// order, and leave each --text=SELECTOR=TEXT in place.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, ...expected] = process.argv.slice(2);
const texts = expected.filter((item) => item.startsWith("--text="));
const lines = expected.filter((item) => !item.startsWith("--text="));
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const page = await browser.newPage();
  const printed = [];
  const failures = [];
  page.on("console", (message) => printed.push(message.text()));
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    const contentType = file.endsWith(".html") ? "text/html" : "text/javascript";
    return fs.existsSync(file)
      ? route.fulfill({ path: file, contentType })
      : route.fulfill({ status: 204 });
  });
  await page.goto("http://127.0.0.1/index.html");
  const deadline = Date.now() + 10000;
  while (!failures.length && printed.length < lines.length && Date.now() < deadline) {
    await page.waitForTimeout(20);
  }
  assert.deepEqual(failures, []);
  assert.deepEqual(printed, lines);
  for (const item of texts) {
    const [, selector, text] = item.split("=");
    const found = await page.evaluate(
      (s) => document.querySelector(s).textContent,
      selector
    );
    assert.equal(found, text);
  }
} finally {
  await browser.close();
}
