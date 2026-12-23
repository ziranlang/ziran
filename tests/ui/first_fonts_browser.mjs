// Check in Chromium that text has its place from the first picture on, and that a font that
// arrives late lays the page out once more.
// ./ziran build tests/ui/first_fonts.tsx --target web -o DIRECTORY/fonts
// node tests/ui/first_fonts_browser.mjs DIRECTORY LATE_FONT.ttf [SCREENSHOTS]
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, lateFont, shots] = process.argv.slice(2);
assert(lateFont, "pass the compiled web fixture directory and a font file");
// Pictures of a page whose scale is only emulated are drawn at another one.
const launch = (scale) =>
  chromium.launch({
    executablePath: "/usr/bin/chromium",
    headless: true,
    args: [
      "--no-sandbox",
      "--use-gl=angle",
      "--use-angle=swiftshader",
      "--enable-unsafe-swiftshader",
      "--window-size=700,600",
      `--force-device-scale-factor=${scale}`
    ]
  });

/** A half of the window's picture, as a PNG file in Base64. */
async function cut({ data, left, scale }) {
  const picture = await createImageBitmap(
    await (await fetch(`data:image/png;base64,${data}`)).blob()
  );
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = 320 * scale;
  canvas.getContext("2d").drawImage(picture, -left * scale, 0);
  return canvas.toDataURL().split(",")[1];
}

/** The largest difference of two pictures in any color. */
async function difference(files) {
  const [a, b] = await Promise.all(
    files.map(async (file) => {
      const picture = await createImageBitmap(
        await (await fetch(`data:image/png;base64,${file}`)).blob()
      );
      const canvas = document.createElement("canvas");
      canvas.width = picture.width;
      canvas.height = picture.height;
      const context = canvas.getContext("2d");
      context.drawImage(picture, 0, 0);
      return context.getImageData(0, 0, canvas.width, canvas.height).data;
    })
  );
  return a.reduce((most, value, i) => Math.max(most, Math.abs(value - b[i])), 0);
}

for (const scale of [1, 1.5]) {
  const browser = await launch(scale);
  try {
    const scissors = await browser.newPage();
    const page = await browser.newPage({ viewport: null });
    let send;
    const asked = new Promise((resolve) => {
      send = resolve;
    });
    await page.route("http://fonts.test/**", async (route) => {
      const name = new URL(route.request().url()).pathname;
      if (name === "/late.ttf") {
        await new Promise((resolve) => {
          send(resolve);
        });
        return route.fulfill({ path: lateFont });
      }
      const file = path.join(directory, name);
      return fs.existsSync(file)
        ? route.fulfill({ path: file })
        : route.fulfill({ status: 404 });
    });
    // Playwright's own pictures wait for all fonts.
    const devtools = await page.context().newCDPSession(page);
    const picture = async (name, x) => {
      await page.waitForTimeout(300);
      const { data } = await devtools.send("Page.captureScreenshot");
      const half = await scissors.evaluate(cut, { data, left: x, scale });
      if (shots) {
        const file = path.join(shots, `${name}-${scale}-${x}.png`);
        fs.writeFileSync(file, half, "base64");
      }
      return half;
    };
    /** The left half before and after the click that adds the right one. */
    const check = async (name) => {
      const first = await picture(`${name}-first`, 0);
      await page.mouse.click(20, 340);
      const left = await picture(name, 0);
      const right = await picture(name, 320);
      // Between two display pixels the same letters may round differently.
      const same = async (other) =>
        (await scissors.evaluate(difference, [left, other])) <= 2;
      assert(await same(first), `${name}: the text moved after a click`);
      assert(await same(right), `${name}: the first text differs from the later one`);
      await page.mouse.click(20, 340);
      console.log(`PASS ${name} at ${scale}`);
      return left;
    };
    await page.goto("http://fonts.test/fonts.html");
    await page.addStyleTag({
      content: '@font-face { font-family: "Late"; src: url("/late.ttf") }'
    });
    await page.locator("canvas").waitFor();
    assert.equal(await page.evaluate(() => devicePixelRatio), scale);
    const looks = [await check("opened")];
    await page.mouse.click(60, 340);
    looks.push(await check("other-fonts"));
    await page.mouse.click(60, 340);
    const arrive = await asked;
    looks.push(await check("before-the-font"));
    arrive();
    await page.evaluate(() => document.fonts.ready);
    looks.push(await check("after-the-font"));
    assert.equal(new Set(looks).size, 4, "the fonts did not change");
  } finally {
    await browser.close();
  }
}
