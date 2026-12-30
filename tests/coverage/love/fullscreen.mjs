// Build fullscreen.lua for web with -o DIRECTORY/index and pass DIRECTORY here.
import assert from "node:assert/strict";
import { join, extname } from "node:path";
import { existsSync } from "node:fs";
import { chromium } from "playwright-core";

const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
  args: ["--enable-unsafe-swiftshader"]
});
try {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  const types = { ".html": "text/html", ".wasm": "application/wasm" };
  await page.route("**/*", (route) => {
    const file = join(process.argv[2], new URL(route.request().url()).pathname);
    return existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[extname(file)] ?? "text/javascript"
        })
      : route.fulfill({ status: 404 });
  });
  const trace = (text) =>
    page.waitForEvent("console", {
      predicate: (message) => message.text() === text,
      timeout: 15000
    });
  try {
    await Promise.all([trace("ready"), page.goto("http://127.0.0.1/index.html")]);
    await page.locator("#ziran-love-canvas").focus();
    for (const event of ["entered", "left"]) {
      await Promise.all([trace("toggle"), trace(event), page.keyboard.press("f")]);
      assert.equal(
        await page.evaluate(() => document.fullscreenElement?.id ?? null),
        event === "entered" ? "ziran-love-canvas" : null
      );
    }
    assert.deepEqual(errors, []);
  } catch (error) {
    console.error(errors);
    throw error;
  }
  console.log("PASS LÖVE keyboard fullscreen entry and exit in Chromium");
} finally {
  await browser.close();
}
