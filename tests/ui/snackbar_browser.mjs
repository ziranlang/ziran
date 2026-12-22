// Check the compiled toast fixture in Chromium at wide and phone sizes.
// ./ziran build tests/ui/snackbar.tsx --target web -o DIRECTORY/snackbar
// node tests/ui/snackbar_browser.mjs DIRECTORY
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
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

/** The contrast between the lightest and darkest pixels of a painted element. */
async function contrast(page, locator) {
  const clip = await locator.boundingBox();
  const image = await page.screenshot({ clip });
  const levels = execFileSync(
    "convert",
    [
      "png:-",
      "-colorspace",
      "LinearGray",
      "-format",
      "%[fx:minima] %[fx:maxima]",
      "info:-"
    ],
    { input: image, encoding: "utf8" }
  );
  const [low, high] = levels.split(" ").map(Number);
  return (high + 0.05) / (low + 0.05);
}

async function check(width, height) {
  const margin = width < 600 ? 8 : 16;
  // A phone keeps its 72 px top bar free above the first toast.
  const top = width < 600 ? 72 + margin : margin;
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
  }, top);
  const box = await at("saved").boundingBox();
  assert.equal(box.x + box.width, width - margin);
  assert.equal(await at("saved").getAttribute("role"), "status");
  assert.equal(await at("saved").getAttribute("aria-live"), "polite");
  assert.equal(await at("saved-close").getAttribute("aria-label"), "Close");
  assert.equal(await at("failed-close").getAttribute("aria-label"), "Dismiss");
  const close = await at("saved-close").boundingBox();
  assert(close.width >= 48 && close.height >= 48);
  if (shots) {
    await page.screenshot({ path: path.join(shots, `web-${width}.png`) });
  }
  await at("page").click();
  assert.equal(await at("page").textContent(), "Tap 1");
  await at("failed").waitFor();
  await gone("saved");
  await page.waitForFunction(
    (top) => document.getElementById("failed")?.getBoundingClientRect().y === top,
    top
  );
  await at("failed-close").click();
  await gone("failed");
  await at("delete").click();
  for (const scheme of ["light", "dark"]) {
    const message = page.locator("#undo .mui-snackbar-message");
    const ratio = await contrast(page, message);
    assert(ratio > 4.5, `${scheme} message contrast ${ratio}`);
    // One 20px line and its padding, whatever the app's paragraphs use.
    assert.equal((await message.boundingBox()).height, 36);
    await at("dark").click();
    await page.waitForTimeout(300);
  }
  await at("undo-close").click();
  await gone("undo");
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
