// Check in Chromium that a model comes back after the graphics context was lost. Its image is
// kept only on the graphics side and has to be read again.
// ./ziran build tests/ui/model_ready.tsx --target web -o DIRECTORY/model
// node tests/ui/model_ready_browser.mjs DIRECTORY [SCREENSHOTS]
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, shots] = process.argv.slice(2);
assert(directory, "pass the compiled web fixture directory");
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  args: [
    "--no-sandbox",
    "--use-gl=angle",
    "--use-angle=swiftshader",
    "--enable-unsafe-swiftshader"
  ]
});

/** How many pixels of a picture are red, as the model is. */
async function red(data) {
  const picture = await createImageBitmap(
    await (await fetch(`data:image/png;base64,${data}`)).blob()
  );
  const canvas = document.createElement("canvas");
  canvas.width = picture.width;
  canvas.height = picture.height;
  const context = canvas.getContext("2d");
  context.drawImage(picture, 0, 0);
  const pixels = context.getImageData(0, 0, canvas.width, canvas.height).data;
  let count = 0;
  for (let i = 0; i < pixels.length; i += 4) {
    count += pixels[i] > 100 && pixels[i + 1] < 60 && pixels[i + 2] < 60;
  }
  return count;
}

try {
  const scissors = await browser.newPage();
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(String(error)));
  page.on("console", (message) => {
    if (/three:|abort/i.test(message.text())) {
      errors.push(message.text());
    }
  });
  await page.addInitScript(() => {
    const original = HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext = function (type, ...rest) {
      const context = original.call(this, type, ...rest);
      if (type === "webgl2" && this.isConnected) {
        window.graphics = context;
      }
      return context;
    };
  });
  await page.route("http://model.test/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  const shown = async (name) => {
    const data = (await page.screenshot()).toString("base64");
    if (shots) {
      fs.writeFileSync(path.join(shots, `${name}.png`), data, "base64");
    }
    return scissors.evaluate(red, data);
  };
  await page.goto("http://model.test/model.html");
  await page.waitForTimeout(3000);
  const first = await shown("first");
  assert(first > 20, `the model shows ${first} red pixels`);
  await page.evaluate(async () => {
    const loss = window.graphics.getExtension("WEBGL_lose_context");
    loss.loseContext();
    await new Promise((resolve) => setTimeout(resolve, 200));
    loss.restoreContext();
  });
  await page.waitForTimeout(1500);
  const again = await shown("again");
  assert.deepEqual(errors, []);
  assert.equal(again, first, "the model after the lost context");
  console.log(`PASS model after a lost context: ${first} red pixels before and after`);
} finally {
  await browser.close();
}
