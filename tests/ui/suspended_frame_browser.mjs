// A frame that waits for a provider ends after its export returned. The page's
// elements must still show what that frame and a waiting event handler changed.
import assert from "node:assert/strict";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import path from "node:path";
import os from "node:os";
import { spawnSync } from "node:child_process";
import { chromium } from "playwright-core";

const root = process.cwd();
const directory = mkdtempSync(path.join(os.tmpdir(), "ziran-suspended-"));
const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}
let browser;
try {
  const build = spawnSync(
    path.join(root, "ziran"),
    [
      "build",
      "tests/ui/suspended_frame.tsx",
      "--target",
      "web",
      "-o",
      path.join(directory, "view")
    ],
    { cwd: root, env, encoding: "utf8" }
  );
  assert.equal(build.status, 0, build.stdout + build.stderr);
  browser = await chromium.launch({ executablePath: "/usr/bin/chromium", env });
  for (let run = 0; run < 5; run++) {
    const page = await browser.newPage({ viewport: { width: 320, height: 240 } });
    const errors = [];
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route("http://127.0.0.1/**", (route) => {
      const name = path.basename(new URL(route.request().url()).pathname);
      const file = path.join(directory, name);
      return name === "reply"
        ? route.fulfill({ body: "ready" })
        : route.fulfill(existsSync(file) ? { path: file } : { status: 404 });
    });
    await page.goto("http://127.0.0.1/view.html");
    const shows = (id, text) =>
      page.waitForFunction(
        ([id, text]) => document.getElementById(id)?.textContent === text,
        [id, text],
        { timeout: 5000 }
      );
    await shows("state", "ready");
    await page.locator("#tap").click();
    await shows("tap", "Taps 1");
    assert.deepEqual(errors, []);
    await page.close();
  }
  console.log("PASS elements follow frames and taps that wait for a provider");
} finally {
  await browser?.close();
  rmSync(directory, { recursive: true, force: true });
}
