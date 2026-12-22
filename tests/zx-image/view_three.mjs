// Opens view-three and holds back what the browser decodes: until a picture is
// there its canvas keeps the earlier frame, then it draws exactly one new one.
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
const grey = [128, 128, 128];
const red = [200, 40, 40];
const blue = [40, 40, 200];
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});
try {
  const page = await browser.newPage({ viewport: { width: 500, height: 300 } });
  const failures = [];
  page.on("console", (message) => {
    if (message.type() === "error") {
      failures.push(message.text());
    }
  });
  page.on("pageerror", (error) => failures.push(error.message));
  await page.addInitScript(() => {
    const decode = window.createImageBitmap.bind(window);
    const waiting = [];
    window.holding = true;
    window.decoded = 0;
    window.createImageBitmap = async (...args) => {
      window.decoded++;
      if (window.holding) {
        await new Promise((resolve) => waiting.push(resolve));
      }
      return decode(...args);
    };
    window.heldPictures = () => waiting.length;
    window.releasePictures = () => {
      window.holding = false;
      waiting.splice(0).forEach((resolve) => resolve());
    };
    // Counts the animation frames in which anything is drawn.
    let drawn = false;
    window.drawnFrames = 0;
    const frame = window.requestAnimationFrame.bind(window);
    for (const name of ["drawArrays", "drawElements"]) {
      const draw = WebGL2RenderingContext.prototype[name];
      WebGL2RenderingContext.prototype[name] = function (...args) {
        if (!drawn) {
          drawn = true;
          window.drawnFrames++;
          frame(() => (drawn = false));
        }
        return draw.apply(this, args);
      };
    }
    const instantiate = WebAssembly.instantiate;
    const keep = (result) => {
      const { exports } = result.instance ?? result;
      for (const value of Object.values(exports)) {
        if (value instanceof WebAssembly.Memory) {
          window.programMemory = value;
        }
      }
      return result;
    };
    WebAssembly.instantiate = (...args) => instantiate(...args).then(keep);
    const streaming = WebAssembly.instantiateStreaming;
    WebAssembly.instantiateStreaming = (...args) => streaming(...args).then(keep);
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
  const pixels = async (points) => {
    const image = (await page.screenshot()).toString("base64");
    return page.evaluate(
      async ([image, points]) => {
        const bitmap = new Image();
        bitmap.src = "data:image/png;base64," + image;
        await bitmap.decode();
        const canvas = new OffscreenCanvas(bitmap.width, bitmap.height);
        const context = canvas.getContext("2d");
        context.drawImage(bitmap, 0, 0);
        return points.map(([x, y]) => [
          ...context.getImageData(x, y, 1, 1).data.slice(0, 3)
        ]);
      },
      [image, points]
    );
  };
  const near = (actual, expected, reason, by = 2) =>
    assert(
      actual.every((value, i) => Math.abs(value - expected[i]) <= by),
      `${reason}: ${actual} instead of ${expected}`
    );
  const quarters = (i) => [
    [i * 100 + 30, 30],
    [i * 100 + 70, 30],
    [i * 100 + 30, 70],
    [i * 100 + 70, 70]
  ];
  const settle = () => page.waitForTimeout(400);
  const click = async (id) => {
    const { x, y, width, height } = await page.locator("#" + id).boundingBox();
    await page.mouse.click(x + width / 2, y + height / 2);
    await settle();
  };
  const left = [150, 150];
  const right = [350, 150];

  await page.goto("http://127.0.0.1/index.html");
  await page.waitForFunction(() => window.heldPictures() === 3);
  await settle();
  for (const color of await pixels([...quarters(0), ...quarters(1), left])) {
    near(color, grey, "before the pictures are there");
  }
  let before = await page.evaluate(() => window.drawnFrames);
  await page.evaluate(() => window.releasePictures());
  await page.waitForFunction((count) => window.drawnFrames > count, before);
  await settle();
  assert.equal((await page.evaluate(() => window.drawnFrames)) - before, 1);
  const png = await pixels(quarters(0));
  near(png[0], red, "first quarter");
  near(png[1], [40, 200, 40], "second quarter");
  near(png[2], blue, "third quarter");
  assert(png[3][0] > 150 && png[3][0] < 230, `transparent quarter: ${png[3]}`);
  for (const [i, name] of [
    [1, "WebP"],
    [2, "AVIF"]
  ]) {
    (await pixels(quarters(i))).forEach((color, j) =>
      near(color, png[j], `${name}, quarter ${j + 1}`, 6)
    );
  }
  near((await pixels([left]))[0], red, "second canvas");

  // The text, the mesh and its click belong to the same program.
  await page.mouse.click(...left);
  await settle();
  assert.match(await page.locator("body").innerText(), /Last picture red/);

  await page.evaluate(() => (window.holding = true));
  await click("swap");
  assert.equal(await page.evaluate(() => window.heldPictures()), 1);
  near((await pixels([left]))[0], red, "the earlier frame stays");
  // The other canvas and the text do not wait.
  await click("break");
  assert.equal(await page.evaluate(() => window.heldPictures()), 2);
  // Hidden, the page draws nothing. Shown again, it has the new picture.
  const hide = (hidden) =>
    page.evaluate((hidden) => {
      for (const [name, value] of [
        ["hidden", hidden],
        ["visibilityState", hidden ? "hidden" : "visible"]
      ]) {
        Object.defineProperty(document, name, { configurable: true, value });
      }
      document.dispatchEvent(new Event("visibilitychange"));
    }, hidden);
  await hide(true);
  before = await page.evaluate(() => window.drawnFrames);
  await page.evaluate(() => window.releasePictures());
  await settle();
  assert.equal(await page.evaluate(() => window.drawnFrames), before);
  await hide(false);
  await settle();
  near((await pixels([left]))[0], blue, "the picture after the tab is shown");

  // A damaged picture is named, and its mesh keeps the material's own colour.
  assert.equal(failures.length, 1, failures.join("\n"));
  assert.match(failures[0], /cannot decode texture \d+ \(image\/webp, \d+ bytes\)/);
  near((await pixels([[450, 50]]))[0], [255, 255, 0], "damaged picture");
  near((await pixels(quarters(1)))[0], red, "its neighbour");
  failures.length = 0;

  await click("move");
  const moved = await pixels([left, right]);
  near(moved[0], grey, "the mesh has left");
  near(moved[1], blue, "the mesh has moved");
  await page.mouse.click(...right);
  await settle();
  assert.match(await page.locator("body").innerText(), /Last picture blue/);

  // A picture nobody shows any more is dropped, also when it arrives late.
  const size = () => page.evaluate(() => window.programMemory.buffer.byteLength);
  const frame = () => page.evaluate(() => new Promise(requestAnimationFrame));
  const press = async (id) => {
    await page.locator("#" + id).click();
    await frame();
    await frame();
  };
  const swaps = async (count) => {
    for (let i = 0; i < count; i++) {
      await page.evaluate(() => (window.holding = true));
      await press("swap");
      await press("swap");
      await page.evaluate(() => window.releasePictures());
      // Enough new scenes to push the unused picture out of the cache.
      for (let j = 0; j < 18; j++) {
        await press("move");
      }
    }
  };
  await swaps(2);
  const first = await size();
  const decoded = await page.evaluate(() => window.decoded);
  await swaps(8);
  const again = (await page.evaluate(() => window.decoded)) - decoded;
  // A leak of eight pictures would be 128 MiB.
  assert(again >= 8, `only ${again} pictures were decoded again`);
  assert((await size()) - first < 32 << 20, `${first} bytes became ${await size()}`);
  await settle();
  near((await pixels([right]))[0], blue, "after many changes");
  assert.deepEqual(failures, []);
  console.log(
    `PASS view-three: ${again} pictures decoded again, memory ${first >> 20} MiB, then ${(await size()) >> 20}`
  );
} finally {
  await browser.close();
}
