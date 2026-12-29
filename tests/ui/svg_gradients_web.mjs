// Run via svg_gradients.py --web after building svg-gradients-web.
import { chromium } from "playwright-core";
import path from "node:path";
import assert from "node:assert/strict";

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
try {
  const page = await browser.newPage({ viewport: { width: 320, height: 240 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://127.0.0.1/**", (route) =>
    route.fulfill({
      path: path.resolve(
        "build",
        path.basename(new URL(route.request().url()).pathname)
      )
    })
  );
  await page.goto("http://127.0.0.1/svg-gradients-web.html");
  await page.locator("canvas").first().waitFor();
  await page.waitForTimeout(1500);
  assert.deepEqual(errors, []);
  await page.screenshot({ path: process.argv[2] });
} finally {
  await browser.close();
}
