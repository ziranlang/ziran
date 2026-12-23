import assert from "node:assert/strict";
import path from "node:path";
import { chromium } from "playwright-core";

// The page of a Ziran app keeps clicks to itself, except those on elements that a module
// marks as its own: a file chooser opens and a download starts. Build first:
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
try {
  const page = await browser.newPage();
  await page.route("http://127.0.0.1/**", (route) =>
    route.fulfill({
      path: path.join(directory, path.basename(new URL(route.request().url()).pathname))
    })
  );
  await page.goto("http://127.0.0.1/dialog-focus-web.html");
  await page.locator("canvas").waitFor();
  await page.waitForTimeout(1000);
  const cancelled = await page.evaluate(() => {
    const seen = {};
    addEventListener("click", (event) => {
      seen[event.target.id] = event.defaultPrevented;
      event.preventDefault();
    });
    for (const [tag, id, own] of [
      ["input", "chooser", true],
      ["a", "download", true],
      ["a", "link", false]
    ]) {
      const element = document.createElement(tag);
      element.id = id;
      if (tag === "input") {
        element.type = "file";
      } else {
        element.href = "#left";
      }
      if (own) {
        element[Symbol.for("ziran.web.hostNode")] = true;
      }
      document.body.append(element);
      element.click();
      element.remove();
    }
    return seen;
  });
  assert.deepEqual(cancelled, { chooser: false, download: false, link: true });
  console.log("Elements of a module keep their click in the browser");
} finally {
  await browser.close();
}
