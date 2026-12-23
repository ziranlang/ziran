// Opens view-storage: the C engine asks storage for text and for values.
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
  const wanted = ["missing true", 'saved {"text":"grün"} true true'];
  const deadline = Date.now() + 30000;
  while (lines.length < wanted.length && !failures.length && Date.now() < deadline) {
    await page.waitForTimeout(20);
  }
  // Later frames must tell nothing again.
  await page.waitForTimeout(200);
  assert.deepEqual(failures, []);
  assert.deepEqual(lines, wanted);
  console.log("PASS view-storage: text and values from one service");
} finally {
  await browser.close();
}
