import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [image, entry] = process.argv.slice(2);
const directory = path.dirname(entry);
const stem = "/" + path.basename(entry);
assert.deepEqual(fs.readFileSync(entry + "-web.zx"), fs.readFileSync(image));
const browser = await chromium.launch({
  headless: true,
  executablePath:
    process.env.CHROMIUM ??
    execFileSync("which", ["chromium"], { encoding: "utf8" }).trim()
});
try {
  const page = await browser.newPage();
  const failures = [];
  page.on("pageerror", (error) => failures.push(error.message));
  const files = new Map([
    [stem + ".html", "text/html"],
    [stem + ".js", "text/javascript"],
    [stem + "-web.zx", "application/octet-stream"],
    [stem + "-native-module.mjs", "text/javascript"],
    [stem + ".wasm", "application/wasm"]
  ]);
  const loaded = new Set();
  await page.route("http://127.0.0.1/**", (route) => {
    const name = new URL(route.request().url()).pathname;
    if (!files.has(name)) {
      return route.abort();
    }
    loaded.add(name);
    return route.fulfill({
      path: path.join(directory, name.slice(1)),
      contentType: files.get(name)
    });
  });
  await page.goto("http://127.0.0.1" + stem + ".html");
  await page
    .locator("#requests")
    .waitFor({ timeout: 10000 })
    .catch((error) => {
      throw Error(failures.join("\n") || error.message);
    });
  assert.equal(
    await page.locator("#requests").textContent(),
    "[false,false,false,false,false,false]"
  );
  for (const [selector, operation] of [
    ["picture", "pictureInPicture"],
    ["sensor", "tilt"],
    ["state", "accessibilityEnabled"]
  ]) {
    const text = await page.locator("#" + selector).textContent();
    assert.ok(text.includes(`window.${operation} is unavailable on this host`), text);
  }
  assert.deepEqual(loaded, new Set(files.keys()));
  assert.deepEqual(failures, []);
  console.log(
    "Chromium ran the identical ZX01 image and checked all six window operations"
  );
} finally {
  await browser.close();
}
