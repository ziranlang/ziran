// Opens a web build and waits until the program has printed every line given.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, ...lines] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});
try {
  const page = await browser.newPage();
  const printed = [];
  const failures = [];
  page.on("console", (message) => printed.push(message.text()));
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  await page.goto("http://127.0.0.1/index.html");
  const deadline = Date.now() + 20000;
  while (!failures.length && !lines.every((line) => printed.includes(line))) {
    assert.ok(Date.now() < deadline, `missing output in ${JSON.stringify(printed)}`);
    await page.waitForTimeout(50);
  }
  assert.deepEqual(failures, []);
} finally {
  await browser.close();
}
