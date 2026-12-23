// Swipe a list in Chromium with touch events: it glides on, a touch stops it, and an
// element gives the finger to its list only when it says so.
// ./ziran build tests/ui/scroll_frame_glide.tsx --target web -o DIRECTORY/glide
// node tests/ui/glide_browser.mjs DIRECTORY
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
try {
  const page = await browser.newPage({
    viewport: { width: 400, height: 400 },
    hasTouch: true
  });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://glide.test/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://glide.test/glide.html");
  await page.locator("#keeps").waitFor({ state: "attached" });
  const cdp = await page.context().newCDPSession(page);
  const touch = (type, x, y) =>
    cdp.send("Input.dispatchTouchEvent", {
      type,
      touchPoints: type === "touchEnd" ? [] : [{ id: 1, x, y }]
    });
  const top = (id) =>
    page.locator(`#${id}`).evaluate((node) => node.getBoundingClientRect().y);
  const swipe = async (x, from, to) => {
    await touch("touchStart", x, from);
    for (let step = 1; step <= 5; step++) {
      await touch("touchMove", x, from + ((to - from) * step) / 5);
    }
    await touch("touchEnd");
  };
  const list = async () => top("first");

  const start = await list();
  await swipe(50, 90, 30);
  const lifted = await list();
  await page.waitForTimeout(100);
  const gliding = await list();
  assert(gliding < lifted && lifted < start, `${start} ${lifted} ${gliding}`);
  await touch("touchStart", 50, 50);
  const held = await list();
  await page.waitForTimeout(200);
  await touch("touchEnd");
  await page.waitForTimeout(200);
  assert.equal(await list(), held);

  const kept = await top("keeps");
  await swipe(50, 270, 220);
  await page.waitForTimeout(100);
  assert.equal(await top("keeps"), kept);
  assert.deepEqual(errors, []);
  console.log(`Web gliding: ${start - lifted} px dragged, ${lifted - held} px glided`);
} finally {
  await browser.close();
}
