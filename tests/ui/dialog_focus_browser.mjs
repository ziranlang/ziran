import assert from "node:assert/strict";
import path from "node:path";
import { chromium } from "playwright-core";

// The steps of dialog_focus.py in a browser, and where the focus is on a touch screen.
// Build first:
//   ./ziran build tests/ui/dialog_focus.tsx --target web -o build/dialog-focus-web
const directory = path.resolve(process.env.BUILD_DIR ?? "build");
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

async function open(options) {
  const page = await browser.newPage({
    viewport: { width: 400, height: 600 },
    ...options
  });
  const lines = [];
  page.on("pageerror", (error) => lines.push(`error ${error.message}`));
  page.on("console", (message) => lines.push(message.text().trim()));
  await page.route("http://127.0.0.1/**", (route) =>
    route.fulfill({
      path: path.join(directory, path.basename(new URL(route.request().url()).pathname))
    })
  );
  await page.goto("http://127.0.0.1/dialog-focus-web.html");
  await page.locator("canvas").waitFor();
  await page.waitForTimeout(2000);
  return {
    page,
    async does(step, action, ...wanted) {
      lines.length = 0;
      await action();
      await page.waitForTimeout(1000);
      assert.deepEqual(lines, wanted, step);
    },
    focused: () => page.evaluate(() => document.activeElement.tagName)
  };
}

try {
  const { page, does, focused } = await open({});
  const press = (key) => () => page.keyboard.press(key);
  const hold = async () => {
    await page.keyboard.down("Enter");
    await page.waitForTimeout(500);
    for (let repeat = 0; repeat < 20; repeat++) {
      await page.keyboard.down("Enter");
      await page.waitForTimeout(30);
    }
    await page.keyboard.up("Enter");
  };
  await page.keyboard.press("Tab");
  await does("a held key opens and does not send", hold, "open field");
  assert.equal(await focused(), "INPUT");
  await does("the field has the focus", press("a"), "typed a");
  const twice = async () => {
    await page.keyboard.press("Enter");
    await page.keyboard.press("Enter");
  };
  await does("two presses send once", twice, "sent", "open nothing");
  await does("a later press opens again", press("Enter"), "open field");
  await does("a held key sends once", hold, "sent", "open nothing");
  await page.keyboard.press("Tab");
  await does("a dialog without a field", press("Enter"), "open note");
  await does("Enter does not close it", press("Enter"));
  await page.keyboard.press("Tab");
  await does("its button does", press("Enter"), "open nothing");
  await page.close();

  const phone = await open({ hasTouch: true, isMobile: true });
  await phone.does(
    "a touch opens",
    async () => {
      const box = await phone.page.getByRole("button", { name: "Ask" }).boundingBox();
      await phone.page.touchscreen.tap(box.x + box.width / 2, box.y + box.height / 2);
    },
    "open field"
  );
  assert.notEqual(await phone.focused(), "INPUT", "the keyboard opens by itself");
  await phone.does("Enter does not close it", () => phone.page.keyboard.press("Enter"));
  await phone.page.close();
  console.log("Dialogs in a browser: focus on the first field, one answer to a press");
} finally {
  await browser.close();
}
