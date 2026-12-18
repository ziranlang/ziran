import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const directory = process.argv[2];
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
try {
  const page = await browser.newPage({ viewport: { width: 600, height: 480 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://floating.test/**", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://floating.test/view.html");
  const player = page.locator("#player-button");
  await player.waitFor();
  async function above(dialog) {
    assert.equal(
      await page.locator("#" + dialog).getAttribute("aria-modal"),
      "true"
    );
    assert.equal(
      await player.evaluate((node) => {
        const r = node.getBoundingClientRect();
        return node.contains(
          document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2)
        );
      }),
      true
    );
  }
  await above("first");
  await player.click();
  assert.equal(await player.textContent(), "Player 1");
  await above("first");
  await page.locator("#menu-anchor").click();
  await page.locator("#menu-item").waitFor();
  await above("first");
  await page.keyboard.press("Escape");
  await page.locator("#menu-item").waitFor({ state: "detached" });
  await page.locator("#nested").click();
  await above("second");
  await player.click();
  assert.equal(await player.textContent(), "Player 2");
  await above("second");
  await page.keyboard.press("Tab");
  assert.equal(
    await page.evaluate(() => document.activeElement.closest("dialog")?.id),
    "second"
  );
  await page.keyboard.press("Escape");
  await above("first");
  await page.keyboard.press("Escape");
  assert.equal(await page.locator("[aria-modal=true]").count(), 0);
  await page.locator("#background").click();
  await player.click();
  assert.equal(await player.textContent(), "Player 3");
  assert.deepEqual(errors, []);
  console.log(
    "PASS web floating player above nested dialogs; reconciliation, pointer access, focus and dismissal"
  );
} finally {
  await browser.close();
}
