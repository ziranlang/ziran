// Edits and clicks view-long: 2000 rows and 600 pictures.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory] = process.argv.slice(2);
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
  const page = await browser.newPage({ viewport: { width: 300, height: 200 } });
  const failures = [],
    lines = [];
  page.on("console", (message) => lines.push(message.text()));
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  await page.goto("http://127.0.0.1/index.html");
  await page.waitForTimeout(2500);
  await page.mouse.click(100, 30);
  await page.mouse.click(100, 10);
  await page.waitForTimeout(500);
  await page.mouse.click(100, 10);
  await page.waitForTimeout(500);
  await page.mouse.move(100, 50);
  await page.mouse.wheel(0, 100000);
  await page.waitForTimeout(500);
  await page.mouse.click(100, 70);
  await page.waitForTimeout(500);
  assert.deepEqual(failures, []);
  assert.deepEqual(
    lines.filter((line) => /^rows? /.test(line)),
    ["row 0", "rows 2001", "rows 2002", "row 1999"]
  );
  console.log("PASS view-long: 2000 rows, 600 pictures, edits in the middle");
} finally {
  await browser.close();
}
