// Types into view-growth and changes its texture. Its memory moves each time.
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
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  const failures = [];
  page.on("console", (message) => {
    if (message.type() === "error") {
      failures.push(message.text());
    }
  });
  page.on("pageerror", (error) => failures.push(error.message));
  await page.addInitScript(() => {
    window.moves = 0;
    const grow = WebAssembly.Memory.prototype.grow;
    WebAssembly.Memory.prototype.grow = function (pages) {
      window.moves++;
      window.programMemory = this;
      return grow.call(this, pages);
    };
  });
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  const corner = async () => {
    const image = (await page.screenshot()).toString("base64");
    return page.evaluate(async (image) => {
      const bitmap = new Image();
      bitmap.src = "data:image/png;base64," + image;
      await bitmap.decode();
      const context = new OffscreenCanvas(1, 1).getContext("2d");
      context.drawImage(bitmap, -200, -50);
      return [...context.getImageData(0, 0, 1, 1).data.slice(0, 3)];
    }, image);
  };
  const near = (actual, expected) =>
    assert(
      actual.every((value, i) => Math.abs(value - expected[i]) <= 2),
      `${actual} instead of ${expected}`
    );
  const label = () => page.locator("#label").innerText();

  await page.goto("http://127.0.0.1/index.html");
  await page.locator("#field").waitFor({ state: "attached" });
  await page.waitForTimeout(800);
  near(await corner(), [200, 40, 40]);
  const before = await page.evaluate(() => window.moves);
  await page.locator("#field").click();
  await page.keyboard.type("Ñandú 𝄞 a", { delay: 60 });
  await page.waitForTimeout(500);
  assert.match(await label(), /^Ñandú 𝄞 a 45$/);
  assert.equal(await page.locator("#field").inputValue(), "Ñandú 𝄞 a");
  await page.locator("#swap").click();
  await page.waitForTimeout(800);
  near(await corner(), [40, 40, 200]);
  await page.locator("#field").click();
  await page.keyboard.press("End");
  await page.keyboard.type("b");
  await page.waitForTimeout(500);
  assert.match(await label(), /^Ñandú 𝄞 ab 66$/);
  assert.deepEqual(failures, []);
  const moves = (await page.evaluate(() => window.moves)) - before;
  assert(moves >= 4, `the memory grew only ${moves} times`);
  console.log(`PASS view-growth: the memory grew ${moves} times`);
} finally {
  await browser.close();
}
