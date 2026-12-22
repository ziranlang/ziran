// A program without a view in the C engine: a coroutine and a service of the view.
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
  await page.waitForTimeout(1500);
  assert.deepEqual(failures, []);
  assert.ok(lines.includes("coroutine\t2\t42\tscroll\ttrue"), lines.join("\n"));
  console.log("PASS view-coroutine: coroutine and scrollBy without a view");
} finally {
  await browser.close();
}
