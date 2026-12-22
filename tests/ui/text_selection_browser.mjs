import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

// Build first: ./ziran build tests/ui/text_selection.tsx --target web
//              -o build/text-selection-web
const directory = path.resolve(process.env.BUILD_DIR ?? "build");
assert.ok(
  existsSync(path.join(directory, "text-selection-web.html")),
  `Build the current text-selection web fixture in ${directory} first`
);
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
try {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.join(
      directory,
      path.basename(new URL(route.request().url()).pathname)
    );
    return existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://127.0.0.1/text-selection-web.html");
  await page.locator("#rich").waitFor({ state: "attached" });
  await page.evaluate(() => {
    const field = document.getElementById("rich");
    field.focus();
    field.setSelectionRange(7, 8);
    document.dispatchEvent(new Event("selectionchange"));
    field.value = "alpha typo omega";
    field.setSelectionRange(8, 8);
    field.dispatchEvent(new InputEvent("input", { bubbles: true }));
  });
  const selection = () =>
    page
      .locator("#rich")
      .evaluate((field) => [field.value, field.selectionStart, field.selectionEnd]);
  assert.deepEqual(await selection(), ["alpha typo omega", 8, 8]);
  await page.keyboard.press("F2");
  assert.deepEqual(await selection(), ["alpha typo omega!", 8, 8]);
  await page.keyboard.press("F3");
  assert.deepEqual(await selection(), ["alpha tyZpo omega!", 9, 9]);
  assert.deepEqual(errors, []);
  console.log("Browser RichEditor middle correction and controlled selection passed");
} finally {
  await browser.close();
}
