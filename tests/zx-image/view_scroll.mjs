// Scrolls view-scroll by program: an element, the page, back, a missing element.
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
  const failures = [];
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
  await page.waitForSelector("canvas");
  // The colours at y 10, 70, 100 and 190.
  const column = async () => {
    const image = (await page.screenshot()).toString("base64");
    return page.evaluate(async (image) => {
      const bitmap = new Image();
      bitmap.src = "data:image/png;base64," + image;
      await bitmap.decode();
      const context = new OffscreenCanvas(300, 200).getContext("2d");
      context.drawImage(bitmap, 0, 0);
      return [10, 70, 100, 190].map((y) => {
        const [r, g, b] = context.getImageData(20, y, 1, 1).data;
        return (r > 128 ? "r" : "") + (g > 128 ? "g" : "") + (b > 128 ? "b" : "");
      });
    }, image);
  };
  const expect = async (what, colors) => {
    let seen;
    for (const end = Date.now() + 30000; Date.now() < end;) {
      seen = await column();
      if (String(seen) === String(colors)) {
        break;
      }
      await page.waitForTimeout(50);
    }
    assert.deepEqual(seen, colors, what);
    assert.deepEqual(failures, [], what);
  };
  const press = async (key) => {
    const line = page.waitForEvent("console", (message) =>
      message.text().startsWith("scrolled ")
    );
    await page.keyboard.press(key);
    return (await line).text().slice(9);
  };
  await expect("at the start", ["r", "b", "rg", "g"]);
  assert.equal(await press("b"), "true");
  await expect("the element", ["b", "b", "rg", "g"]);
  assert.equal(await press("p"), "true");
  await expect("the page", ["b", "rg", "g", "g"]);
  assert.equal(await press("u"), "true");
  await expect("back to the top", ["b", "b", "rg", "g"]);
  assert.equal(await press("m"), "false");
  console.log("PASS view-scroll: element, page, limits and a missing element");
} finally {
  await browser.close();
}
