// Check the compiled toast fixture in Chromium at wide and phone sizes.
// ./ziran build tests/ui/snackbar.tsx --target web -o DIRECTORY/snackbar
// node tests/ui/snackbar_browser.mjs DIRECTORY
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, shots] = process.argv.slice(2);
assert(directory, "pass the compiled web fixture directory");
const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  env,
  args: [
    "--no-sandbox",
    "--use-gl=angle",
    "--use-angle=swiftshader",
    "--enable-unsafe-swiftshader"
  ]
});

async function check(width, height) {
  const margin = width < 600 ? 8 : 16;
  const page = await browser.newPage({ viewport: { width, height } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://toast.test/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://toast.test/snackbar.html");
  const at = (id) => page.locator("#" + id);
  const gone = (id) => at(id).waitFor({ state: "hidden", timeout: 6000 });
  await at("save").click();
  await at("fail").click();
  await at("failed").waitFor();
  await page.waitForFunction((top) => {
    const saved = document.getElementById("saved")?.getBoundingClientRect();
    const failed = document.getElementById("failed")?.getBoundingClientRect();
    return saved?.y === top && failed && failed.y === saved.bottom + 8;
  }, margin);
  const box = await at("saved").boundingBox();
  assert.equal(box.x + box.width, width - margin);
  assert.equal(await at("saved").getAttribute("role"), "status");
  assert.equal(await at("saved").getAttribute("aria-live"), "polite");
  assert.equal(await at("saved-close").getAttribute("aria-label"), "Close");
  assert.equal(await at("failed-close").getAttribute("aria-label"), "Dismiss");
  const close = await at("saved-close").boundingBox();
  assert(close.width >= 40 && close.height >= 40);
  if (shots) {
    await page.screenshot({ path: path.join(shots, `web-${width}.png`) });
  }
  await at("page").click();
  assert.equal(await at("page").textContent(), "Tap 1");
  await at("failed").waitFor();
  await gone("saved");
  await page.waitForFunction(
    (top) => document.getElementById("failed")?.getBoundingClientRect().y === top,
    margin
  );
  await at("failed-close").click();
  await gone("failed");
  await at("open").click();
  await at("reset").click();
  await at("failed-close").click();
  await gone("failed");
  await at("reset").waitFor();
  assert.deepEqual(errors, []);
  await page.close();
  console.log(`${width}x${height}: web position, stacking, auto-hide and close passed`);
}

try {
  await Promise.all([check(800, 600), check(360, 640)]);
} finally {
  await browser.close();
}
