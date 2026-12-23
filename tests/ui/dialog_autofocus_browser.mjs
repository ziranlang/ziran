import assert from "node:assert/strict";
import path from "node:path";
import { chromium } from "playwright-core";

// Where the focus is at the start and in an open dialog: the same for the browser's own
// elements and for ours, whether a mouse or a key opened it. Build first:
//   ./ziran build tests/ui/dialog_autofocus.tsx --target web -o build/dialog-autofocus-web
const built = path.resolve(process.env.BUILD_DIR ?? "build");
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

async function focused(name) {
  const page = await browser.newPage({ viewport: { width: 400, height: 600 } });
  const result = {};
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.basename(new URL(route.request().url()).pathname);
    return route.fulfill({
      path: path.join(
        file === "dialog_autofocus.html" ? import.meta.dirname : built,
        file
      )
    });
  });
  const at = () => page.evaluate(() => document.activeElement.id);
  for (let index = 0; index < 5; index++) {
    for (const by of ["mouse", "key"]) {
      await page.goto(`http://127.0.0.1/${name}`);
      const show = page.locator("#show" + index);
      await show.waitFor({ state: "attached" });
      await page.waitForTimeout(name === "dialog_autofocus.html" ? 200 : 1200);
      result.start = await at();
      if (by === "mouse") {
        const box = await show.boundingBox();
        await page.mouse.click(box.x + 5, box.y + 5);
      } else {
        await show.focus();
        await page.keyboard.press("Enter");
      }
      await page.waitForTimeout(400);
      result[`${index} by ${by}`] = await at();
    }
  }
  await page.close();
  return result;
}

try {
  const own = await focused("dialog_autofocus.html"),
    ours = await focused("dialog-autofocus-web.html");
  assert.equal(own.start, "show1");
  assert.equal(own["1 by mouse"], "a1");
  assert.equal(own["2 by key"], "b2");
  assert.deepEqual(ours, own);
  console.log("Focus in a browser: ours at the start and in a dialog as the browser's");
} finally {
  await browser.close();
}
