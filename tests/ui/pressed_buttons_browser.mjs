// Check pressed buttons in Chromium with light and dark system colors.
// ./ziran build tests/ui/pressed_buttons.tsx --target web -o DIRECTORY/pressed
// node tests/ui/pressed_buttons_browser.mjs DIRECTORY [SCREENSHOTS]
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

/** Read each pressed button's face and icon colors from the rendered page. */
async function measure(image) {
  const bitmap = await createImageBitmap(await (await fetch(image)).blob());
  const canvas = document.createElement("canvas");
  canvas.width = bitmap.width;
  canvas.height = bitmap.height;
  const context = canvas.getContext("2d");
  context.drawImage(bitmap, 0, 0);
  const color = (x, y) => [
    ...context.getImageData(Math.round(x), Math.round(y), 1, 1).data.slice(0, 3)
  ];
  const luminance = (rgb) => {
    const [r, g, b] = rgb.map((value) => {
      const part = value / 255;
      return part <= 0.04045 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4;
    });
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
  };
  const background = color(300, 450);
  return [...document.querySelectorAll('button[aria-pressed="true"]')].map((button) => {
    const box = button.getBoundingClientRect();
    const face = color(box.x + 5, box.y + box.height / 2);
    const icon = color(box.x + box.width / 2, box.y + box.height / 2 - 2);
    const levels = [luminance(face), luminance(icon)].sort((x, y) => y - x);
    return {
      id: button.id,
      painted: face.some((value, index) => value !== background[index]),
      contrast: (levels[0] + 0.05) / (levels[1] + 0.05)
    };
  });
}

try {
  for (const colorScheme of ["light", "dark"]) {
    const page = await browser.newPage({
      colorScheme,
      viewport: { width: 400, height: 500 }
    });
    await page.route("http://pressed.test/**", (route) => {
      const file = path.join(directory, new URL(route.request().url()).pathname);
      return fs.existsSync(file)
        ? route.fulfill({ path: file })
        : route.fulfill({ status: 404 });
    });
    await page.goto("http://pressed.test/pressed.html");
    await page.locator("#filled-pressed").waitFor();
    await page.waitForTimeout(400);
    await page.mouse.move(300, 450);
    const image = await page.screenshot({
      path: shots && path.join(shots, `pressed-web-${colorScheme}.png`)
    });
    const buttons = await page.evaluate(
      measure,
      `data:image/png;base64,${image.toString("base64")}`
    );
    assert.equal(buttons.length, 6);
    // Canvas pixels can still be correct when the accessible targets are hidden.
    const pressed = page.getByRole("button", { pressed: true });
    assert.equal(await pressed.count(), buttons.length);
    for (const button of await pressed.all()) {
      await button.click({ trial: true });
    }
    for (const { id, painted, contrast } of buttons) {
      assert(painted, `${colorScheme} ${id} has no background`);
      assert(contrast >= 3, `${colorScheme} ${id} contrast ${contrast}`);
    }
    console.log(`${colorScheme}: web pressed buttons passed`);
    await page.close();
  }
} finally {
  await browser.close();
}
