// Open a directory or its HTML entry and wait for printed or visible text.
// Without expected text, require some output. Errors fail.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [target, text, edit, updated] = process.argv.slice(2);
const fileTarget = fs.statSync(target).isFile();
const directory = fileTarget ? path.dirname(target) : target;
const entry = fileTarget ? path.basename(target) : "index.html";
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const page = await browser.newPage();
  const printed = [];
  const failures = [];
  page.on("console", (message) =>
    (message.type() === "error" ? failures : printed).push(message.text())
  );
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("**/*", (route) => {
    const url = new URL(route.request().url());
    const file = path.join(directory, url.pathname);
    return url.hostname === "127.0.0.1" && fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  await page.goto(`http://127.0.0.1/${encodeURIComponent(entry)}`);
  async function expectOutput(expected) {
    const deadline = Date.now() + 30000;
    let shown = "";
    while (!failures.length && Date.now() < deadline) {
      shown = [...printed, await page.evaluate(() => document.body.textContent)].join(
        "\n"
      );
      if (expected ? shown.includes(expected) : shown.trim()) {
        break;
      }
      await page.waitForTimeout(50);
    }
    assert.deepEqual(failures, []);
    assert(
      expected ? shown.includes(expected) : shown.trim(),
      `the page shows: ${shown}`
    );
  }
  await expectOutput(text);
  if (edit) {
    await page.waitForFunction(() => typeof globalThis.ziranHotReload === "function");
    printed.length = 0;
    await page.evaluate(
      (bytes) =>
        globalThis.ziranHotReload({ kind: "zx", image: new Uint8Array(bytes) }),
      [...fs.readFileSync(edit)]
    );
    await expectOutput(updated);
  }
} finally {
  await browser.close();
}
