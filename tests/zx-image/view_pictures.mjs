// Pictures a program loads itself: formats, sizes, one handle in several places,
// replaced and released ones, a damaged and a large one, and a page closed early.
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
const colors = [
  [200, 40, 40],
  [40, 200, 40],
  [40, 40, 200],
  [240, 240, 240]
];
const empty = [128, 128, 128];
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});
const failures = [];
async function open() {
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  page.on("console", (message) => {
    if (message.type() === "error") {
      failures.push(message.text());
    }
  });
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
  return page;
}
try {
  const page = await open();
  const pixels = async () => {
    const image = (await page.screenshot()).toString("base64");
    return page.evaluate(async (image) => {
      const bitmap = new Image();
      bitmap.src = "data:image/png;base64," + image;
      await bitmap.decode();
      const context = new OffscreenCanvas(400, 300).getContext("2d");
      context.drawImage(bitmap, 0, 0);
      return [...context.getImageData(0, 0, 400, 300).data];
    }, image);
  };
  // Every [x, y, color] must appear within 30 seconds.
  const expect = async (what, points) => {
    let wrong;
    for (const end = Date.now() + 30000; Date.now() < end;) {
      const data = await pixels();
      wrong = points.find(([x, y, color]) =>
        color.some((value, i) => Math.abs(value - data[(y * 400 + x) * 4 + i]) > 12)
      );
      if (!wrong) {
        break;
      }
      await page.waitForTimeout(50);
    }
    assert.equal(wrong, undefined, `${what}: missing at ${wrong}`);
    assert.deepEqual(failures, [], what);
  };
  const quarters = (x, y, w, h) =>
    colors.map((color, i) => [
      Math.floor(x + w * (i % 2 ? 0.75 : 0.25)),
      Math.floor(y + h * (i > 1 ? 0.75 : 0.25)),
      color
    ]);
  const states = async () => {
    const line = page.waitForEvent("console", (message) =>
      message.text().startsWith("states ")
    );
    await page.keyboard.press("r");
    return (await line).text().split(" ").slice(1);
  };

  const row = Array.from({ length: 6 }, (_, i) => quarters(i * 48, 0, 48, 40)).flat();
  await expect("each format in its own size", row);
  assert.deepEqual(await states(), Array(6).fill("ready"));
  // The picture's fourth quarter is half transparent.
  await expect("object-fit and a moved picture", [
    [310, 20, empty],
    ...quarters(326, 0, 48, 40).slice(0, 3),
    ...[
      [325, 50],
      [375, 50],
      [325, 70]
    ].map(([x, y], i) => [x, y, colors[i]]),
    ...quarters(320, 92, 48, 40).slice(0, 3),
    [310, 85, empty],
    [380, 120, empty]
  ]);
  await page.keyboard.press("s");
  await expect("one picture in three places", [
    ...row,
    ...quarters(0, 200, 96, 80),
    ...quarters(96, 200, 100, 100)
  ]);
  await page.keyboard.press("p");
  await expect("a height from the width", quarters(0, 40, 200, 166));
  await page.keyboard.press("l");
  await expect("a large picture", [...quarters(0, 40, 200, 150), [100, 195, empty]]);
  await page.keyboard.press("p");
  await expect("a replaced picture", quarters(0, 40, 200, 166));
  await page.keyboard.press("d");
  await expect("a damaged picture", [[50, 60, empty], ...row]);
  assert.equal((await states()).at(-1), "failed");
  await page.keyboard.press("c");
  await expect("released pictures", [[12, 10, empty]]);
  await page.keyboard.press("p");
  await expect("a picture after releasing", quarters(0, 40, 200, 166));
  // Close while the large picture is still being decoded.
  for (let i = 0; i < 3; i++) {
    const early = await open();
    await early.keyboard.press("l");
    await early.evaluate(() =>
      window.dispatchEvent(new PageTransitionEvent("pagehide"))
    );
    await early.waitForTimeout(500);
    await early.close();
  }
  assert.deepEqual(failures, []);
  console.log("PASS view-pictures: six formats, sizes, textures, released and damaged");
} finally {
  await browser.close();
}
