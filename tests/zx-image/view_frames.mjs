// Steps the frames of view-frames by hand and checks what each of them runs:
// no hidden handler, one update for nested bindings, no rebuild for scrolling.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const page = await browser.newPage({ viewport: { width: 400, height: 400 } });
  const lines = [];
  const failures = [];
  page.on("console", (message) => {
    if (message.type() === "error") {
      failures.push(message.text());
    } else if (message.type() === "log") {
      lines.push(message.text());
    }
  });
  page.on("pageerror", (error) => failures.push(error.message));
  await page.addInitScript(() => {
    let next = 0;
    let time = 0;
    const pending = new Map();
    window.requestAnimationFrame = (callback) => {
      pending.set(++next, callback);
      return next;
    };
    window.cancelAnimationFrame = (id) => pending.delete(id);
    window.pendingFrames = () => pending.size;
    window.stepFrame = () => {
      time += 1000 / 60;
      const callbacks = [...pending.values()];
      pending.clear();
      callbacks.forEach((callback) => callback(time));
    };
  });
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  await page.goto("http://127.0.0.1/index.html");
  await page.locator("#scroller").waitFor({ state: "attached" });
  const step = (count) =>
    page.evaluate((count) => {
      for (let i = 0; i < count; i++) {
        window.stepFrame();
      }
    }, count);
  const click = async (id) => {
    const { x, y, width, height } = await page.locator("#" + id).boundingBox();
    await page.mouse.click(x + width / 2, y + height / 2);
  };
  const report = async () => {
    lines.length = 0;
    await Promise.all([
      page.waitForEvent("console", (message) => message.type() === "log"),
      click("report")
    ]);
    assert.deepEqual(failures, []);
    return JSON.parse(lines[0]);
  };
  const top = async () =>
    (await page.locator("#content").boundingBox()).y -
    (await page.locator("#scroller").boundingBox()).y;

  await step(3);
  // Many refreshes before the next frame still ask for that one frame.
  for (let i = 0; i < 20; i++) {
    await page.mouse.move(10 + i, 300);
  }
  assert.equal(await page.evaluate(() => window.pendingFrames()), 1);

  // What COUNT frames add to the counters, without the refresh of the click that
  // reports them.
  const during = async (count) => {
    const start = await report();
    const refreshed = await report();
    await step(count);
    const end = await report();
    const added = (name) => end[name] - 2 * refreshed[name] + start[name];
    return {
      calls: added("calls"),
      nested: added("nested"),
      builds: added("builds"),
      order: end.order
    };
  };
  assert.equal((await during(5)).calls, 5);
  await click("hide");
  assert.equal((await during(5)).calls, 0, "a hidden element's handler ran");
  await click("hide");

  // Every handler runs before the bindings, and the outer update covers the inner.
  await click("nested");
  assert.deepEqual(await during(4), {
    calls: 4,
    nested: 4,
    builds: 0,
    order: Array(4).fill(["parent", "child"]).flat()
  });
  assert.match(await page.locator("#child").innerText(), /^child \d+$/);
  await click("idle");

  for (const [to, expected] of [
    [40, -40],
    [99999, -500],
    [-10, 0]
  ]) {
    await click("to" + to);
    assert.equal((await during(2)).builds, 0);
    assert.equal(await top(), expected);
  }
} finally {
  await browser.close();
}
