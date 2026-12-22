// Click, tap and type in list boxes in Chromium.
// ./ziran build tests/ui/list_box.tsx --target web -o DIRECTORY/list
// node tests/ui/list_box_browser.mjs DIRECTORY [SCREENSHOT]
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory, shot] = process.argv.slice(2);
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
  const context = await browser.newContext({
    viewport: { width: 620, height: 640 },
    hasTouch: true
  });
  const page = await context.newPage();
  const lines = [];
  const errors = [];
  page.on("console", (message) => lines.push(message.text()));
  page.on("pageerror", (error) => errors.push(String(error)));
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          body: fs.readFileSync(file),
          contentType: types[path.extname(file)] ?? "application/wasm"
        })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://list.test/list.html");
  const picked = () =>
    /picked (.*)/.exec(lines.findLast((x) => /picked/.test(x)) ?? "")?.[1];
  const expect = async (text) => {
    for (let i = 0; i < 100 && picked() !== text; i++) {
      await page.waitForTimeout(50);
    }
    assert.equal(picked(), text, errors.join("\n"));
  };
  await page.waitForSelector("select#many", { state: "attached" });
  await expect("");
  /** The middle of an option, from the element that assistive programs see. */
  const place = async (list, name) => {
    const box = await page
      .locator(`select#${list} option`, { hasText: new RegExp(`^${name}$`) })
      .evaluate((option) => {
        const { x, y, width, height } = option.getBoundingClientRect();
        return { x: x + width / 2, y: y + height / 2 };
      });
    return [box.x, box.y];
  };
  const chosen = (list) =>
    page
      .locator(`select#${list}`)
      .evaluate((select) => [...select.selectedOptions].map((x) => x.text.trim()));

  assert.deepEqual(await chosen("b1"), ["Red", "Blue"]);
  await page.mouse.click(...(await place("many", "row 1")));
  await expect("many=row 1");
  await page.keyboard.down("Control");
  await page.mouse.click(...(await place("many", "row 3")));
  await page.keyboard.up("Control");
  await expect("many=row 1+row 3");
  assert.deepEqual(await chosen("many"), ["row 1", "row 3"]);
  await page.keyboard.press("Shift+ArrowDown");
  await expect("many=row 3+row 4");
  await page.touchscreen.tap(...(await place("held", "a")));
  await expect("held=a+b");
  await page.touchscreen.tap(...(await place("held", "b")));
  await expect("held=a");
  await page.mouse.click(...(await place("one", "row 2")));
  await expect("one=row 2");
  if (shot) {
    await page.screenshot({ path: shot });
  }
  assert.deepEqual(errors, []);
  console.log("PASS list boxes in the browser take clicks, taps and keys");
} finally {
  await browser.close();
}
