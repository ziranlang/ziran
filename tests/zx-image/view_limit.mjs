// Opens a page of view_limit.py, clicks its button and expects ERROR or none.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, expected] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const page = await browser.newPage({ viewport: { width: 400, height: 200 } });
  const lines = [];
  const failures = [];
  page.on("console", (message) =>
    (message.type() === "error" ? failures : lines).push(message.text())
  );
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
  await page.locator("#more").waitFor({ state: "attached" });
  await page.waitForTimeout(500);
  assert.deepEqual(failures, []);
  await page.locator("#more").dispatchEvent("click");
  await page.waitForTimeout(1500);
  assert(lines.includes("clicked"), lines.join("\n"));
  if (expected) {
    assert.match(failures.join("\n"), RegExp(expected));
  } else {
    assert.deepEqual(failures, []);
  }
} finally {
  await browser.close();
}
