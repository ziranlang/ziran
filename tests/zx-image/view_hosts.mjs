// Opens a page of view-hosts and checks viewport(), bounds() and focus() while
// the program starts, after a click, after a resize and after scrolling.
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
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const page = await browser.newPage({ viewport: { width: 500, height: 400 } });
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
  const report = async (name, count) => {
    const deadline = Date.now() + 30000;
    for (;;) {
      assert.deepEqual(failures, []);
      const found = lines
        .flatMap((text) => text.split("\n"))
        .filter((line) => line.startsWith(name));
      if (found.length === count) {
        return JSON.parse(found[count - 1].slice(name.length));
      }
      assert(Date.now() < deadline, `no report ${count} of ${name}: ${lines}`);
      await page.waitForTimeout(20);
    }
  };
  await page.goto("http://127.0.0.1/index.html");
  // The program also learns whether its window has focus or fills the screen.
  const extent = ({ width, height }) => ({ width, height });
  const [size, noBounds, noFocus] = await report("start", 1);
  assert.deepEqual(extent(size), { width: 500, height: 400 });
  assert.match(noBounds, /bounds host is unavailable/);
  assert.match(noFocus, /focus host is unavailable/);

  const field = page.getByLabel("field");
  const button = page.getByRole("button", { name: "ask" });
  const measured = async () => {
    const box = await field.boundingBox();
    return Object.fromEntries(
      Object.entries(box).map(([key, n]) => [key, Math.round(n)])
    );
  };
  // Press the button by keyboard so that it can stay out of sight.
  const ask = async (count) => {
    await button.focus();
    await page.keyboard.press("Enter");
    return report("asked", count);
  };
  // The program also gets offsets, borders and scroll sizes. The browser's own box
  // has the place and size.
  const place = ({ x, y, width, height }) => ({ x, y, width, height });
  const [opened, first, missing] = await ask(1);
  assert.deepEqual(extent(opened), { width: 500, height: 400 });
  assert.deepEqual(place(first), await measured());
  assert.equal(missing, null);

  // Typing goes to the caret that focus() chose.
  await page.waitForFunction(() => document.activeElement?.matches("input"));
  await page.keyboard.type("X");
  await page.waitForFunction(() => document.activeElement.value === "heXllo");

  // The canvas can have its new width before the browser tells the page of it.
  await page.evaluate(() => {
    const frame = (then) => requestAnimationFrame(() => requestAnimationFrame(then));
    addEventListener("resize", () => frame(() => (window.resized = true)));
  });
  await page.setViewportSize({ width: 380, height: 300 });
  await page.waitForFunction(() => window.resized);
  const [resized, narrow] = await ask(2);
  assert.deepEqual(extent(resized), { width: 380, height: 300 });
  assert.deepEqual(place(narrow), await measured());

  await page.mouse.move(200, 250);
  await page.mouse.wheel(0, 60);
  await page.waitForFunction(
    (y) => document.querySelector("input").getBoundingClientRect().y < y - 50,
    narrow.y
  );
  const scrolled = await measured();
  await page.mouse.click(200, 4);
  const [, moved] = await ask(3);
  assert.deepEqual(place(moved), await measured());
  assert(scrolled.y < narrow.y);
  assert.deepEqual(failures, []);
} finally {
  await browser.close();
}
