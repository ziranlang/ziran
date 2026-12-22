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
  // The view paints one canvas. The picture starts below the heading at 16, 52.
  const read = async () => {
    const image = (await page.screenshot()).toString("base64");
    return page.evaluate(async (image) => {
      const bitmap = new Image();
      bitmap.src = "data:image/png;base64," + image;
      await bitmap.decode();
      const context = new OffscreenCanvas(540, 280).getContext("2d");
      context.drawImage(bitmap, -16, -52);
      const pixels = context.getImageData(0, 0, 540, 280).data;
      let green = 0;
      for (let i = 0; i < pixels.length; i += 4) {
        if (
          pixels[i] < 50 &&
          pixels[i + 1] > 65 &&
          pixels[i + 1] < 140 &&
          pixels[i + 2] < 110
        ) {
          green++;
        }
      }
      const pixel = (x, y) => [
        ...pixels.slice((y * 540 + x) * 4, (y * 540 + x) * 4 + 4)
      ];
      return {
        green,
        center: pixel(190, 100),
        left: pixel(10, 200),
        right: pixel(520, 200)
      };
    }, image);
  };
  let observed = await read();
  for (const end = Date.now() + 10000; observed.green <= 8000 && Date.now() < end;) {
    await page.waitForTimeout(100);
    observed = await read();
  }
  assert(observed.green > 8000, `green diagram pixels: ${observed.green}`);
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
  console.log("PASS SVG graphics handle actual web decoder and pixels");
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
