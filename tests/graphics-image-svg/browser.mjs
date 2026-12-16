import assert from "node:assert/strict";
import fs from "node:fs/promises";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, url] = process.argv.slice(2);
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  headless: true
});
let page;
const messages = [],
  errors = [];
try {
  page = await browser.newPage({
    viewport: { width: 600, height: 360 },
    colorScheme: "light"
  });
  page.on("console", (message) => messages.push(message.text()));
  page.on("pageerror", (error) => errors.push(String(error)));
  await page.goto(url);
  await page.waitForFunction(() => {
    const image = document.querySelector("#architecture canvas");
    return (
      image instanceof HTMLCanvasElement && image.width === 540 && image.height === 280
    );
  });
  await page.waitForFunction(() => {
    const image = document.querySelector("#architecture canvas");
    const pixels = image
      .getContext("2d")
      .getImageData(0, 0, image.width, image.height).data;
    let green = 0;
    for (let i = 0; i < pixels.length; i += 4) {
      if (
        pixels[i] < 50 &&
        pixels[i + 1] > 65 &&
        pixels[i + 1] < 140 &&
        pixels[i + 2] < 110 &&
        pixels[i + 3] > 240
      ) {
        green++;
      }
    }
    return green > 8000;
  });
  const observed = await page.locator("#architecture canvas").evaluate((image) => {
    const pixels = image
      .getContext("2d")
      .getImageData(0, 0, image.width, image.height).data;
    const pixel = (x, y) =>
      Array.from(
        pixels.slice((y * image.width + x) * 4, (y * image.width + x) * 4 + 4)
      );
    return {
      width: image.width,
      height: image.height,
      center: pixel(190, 100),
      left: pixel(10, 200),
      right: pixel(520, 200)
    };
  });
  assert.deepEqual(
    observed.center,
    [18, 104, 79, 255],
    "canonical SVG green image box painted"
  );
  assert.deepEqual(
    observed.left,
    [255, 255, 255, 255],
    "canonical SVG left node painted"
  );
  assert.deepEqual(
    observed.right,
    [255, 255, 255, 255],
    "canonical SVG right node painted"
  );
  await page.waitForTimeout(100);
  assert(
    messages.some((line) =>
      line.includes("PASS SVG record authentication and rejection cases")
    ),
    messages.join("\n")
  );
  assert(
    messages.some((line) => line.includes("PASS SVG actual platform decoder ready")),
    messages.join("\n")
  );
  assert.deepEqual(errors, []);
  await page.screenshot({ path: path.join(directory, "svg-web.png") });
  await fs.writeFile(
    path.join(directory, "web-results.json"),
    JSON.stringify({ status: "passed", observed, messages }, null, 2) + "\n"
  );
  console.log("PASS SVG graphics handle actual web decoder and canvas pixels");
} catch (error) {
  if (page) {
    await page.screenshot({ path: path.join(directory, "svg-web-failed.png") });
    await fs.writeFile(
      path.join(directory, "web-failed.json"),
      JSON.stringify(
        {
          error: String(error),
          messages,
          errors,
          body: (await page.locator("body").innerHTML()).slice(0, 4000)
        },
        null,
        2
      ) + "\n"
    );
  }
  console.error(JSON.stringify({ messages, errors }));
  throw error;
} finally {
  await browser.close();
}
