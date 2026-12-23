// Fields keep a background and border of their own in the browser, as in Chromium.
// ./ziran build tests/ui/styled_fields.tsx --target web -o DIRECTORY/index
// node tests/ui/styled_fields_browser.mjs DIRECTORY
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const directory = process.argv[2];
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
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript"
};
try {
  const page = await browser.newPage({ viewport: { width: 400, height: 200 } });
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          body: fs.readFileSync(file),
          contentType: types[path.extname(file)] ?? "application/wasm"
        })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://fields.test/index.html");
  await page.waitForSelector("select", { state: "attached" });
  await page.waitForTimeout(500);
  const shot = (await page.screenshot()).toString("base64");
  /* The border, the background and how many light pixels the arrow's place has. */
  const seen = await page.evaluate(async (data) => {
    const image = new Image();
    image.src = "data:image/png;base64," + data;
    await image.decode();
    const canvas = document.createElement("canvas");
    [canvas.width, canvas.height] = [image.width, image.height];
    const context = canvas.getContext("2d");
    context.drawImage(image, 0, 0);
    const at = (x, y) => [...context.getImageData(x, y, 1, 1).data].slice(0, 3).join();
    return [0, 1, 2, 3].map((row) => {
      const top = 20 + row * 44;
      const corner = context.getImageData(194, top + 6, 20, 20).data;
      let light = 0;
      for (let i = 0; i < corner.length; i += 4) {
        light += corner[i] > 200;
      }
      return [at(100, top), at(150, top + 5), light];
    });
  }, shot);
  for (const [row, name] of ["list", "input", "button"].entries()) {
    assert.deepEqual(seen[row].slice(0, 2), ["64,192,128", "32,48,64"], name);
  }
  assert(seen[0][2] > 5, "a list with its own colors has an arrow");
  assert.equal(seen[1][2], 0);
  assert.equal(seen[3][1], "255,255,255", "a list without colors looks as before");
  console.log("PASS fields keep their own colors in the browser");
} finally {
  await browser.close();
}
