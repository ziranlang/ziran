import { chromium } from "playwright-core";
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import assert from "node:assert/strict";

const directory = process.argv[2] || "/tmp/ziran-pinch-web";
const server = http.createServer((req, res) => {
  const file = path.join(directory, new URL(req.url, "http://local").pathname);
  if (!fs.existsSync(file)) {
    res.writeHead(404).end();
    return;
  }
  res.setHeader(
    "Content-Type",
    file.endsWith(".wasm")
      ? "application/wasm"
      : file.endsWith(".html")
        ? "text/html"
        : "text/javascript"
  );
  fs.createReadStream(file).pipe(res);
});
await new Promise((r) => server.listen(0, "127.0.0.1", r));
let browser;
try {
  browser = await chromium.launch({
    executablePath: "/usr/bin/chromium",
    headless: true,
    args: [
      "--no-sandbox",
      "--use-gl=angle",
      "--use-angle=swiftshader",
      "--enable-unsafe-swiftshader"
    ]
  });
  const page = await browser.newPage({
    viewport: { width: 400, height: 700 },
    hasTouch: true
  });
  const errors = [];
  page.on("pageerror", (e) => errors.push(e.message));
  await page.goto(`http://127.0.0.1:${server.address().port}/index.html`);
  await page.locator("#status").waitFor();
  const cdp = await page.context().newCDPSession(page);
  const touch = (type, points) =>
    cdp.send("Input.dispatchTouchEvent", {
      type,
      touchPoints: points.map(([id, x, y]) => ({ id, x, y }))
    });
  const status = () => page.locator("#status").textContent();
  await touch("touchStart", [[7, 50, 100]]);
  await touch("touchStart", [
    [7, 50, 100],
    [42, 150, 100]
  ]);
  assert.equal(await status(), "start:1:100:100");
  await touch("touchMove", [
    [7, 25, 110],
    [42, 225, 110]
  ]);
  assert.equal(await status(), "move:2:125:110");
  await touch("touchEnd", [[7, 25, 110]]);
  assert.equal(await status(), "end:2:125:110");
  await touch("touchMove", [[42, 245, 110]]);
  await page.waitForFunction(
    () => document.querySelector("#status").textContent === "pan:20"
  );
  assert.equal(await status(), "pan:20");
  await touch("touchEnd", []);
  assert.equal(await page.locator("#clicks").textContent(), "0");
  await touch("touchStart", [
    [8, 50, 200],
    [9, 150, 200]
  ]);
  await touch("touchCancel", []);
  assert.match(await status(), /^cancel:/);
  await touch("touchStart", [
    [17, 50, 200],
    [19, 150, 200]
  ]);
  await page.evaluate(() => document.getElementById("toggle").click());
  assert.equal(await page.locator("#gesture").count(), 0);
  await touch("touchEnd", []);
  await page.evaluate(() => document.getElementById("toggle").click());
  assert.match(await status(), /^cancel:/);
  await touch("touchStart", [[27, 50, 200]]);
  await touch("touchMove", [[27, 70, 200]]);
  await page.waitForFunction(
    () => document.querySelector("#status").textContent === "pan:20"
  );
  await touch("touchEnd", []);
  assert.deepEqual(errors, []);
  console.log(
    "Actual ZX01 browser/Wasm pinch start, cumulative scale/focal, lift-to-pan, cancel, no clicks passed"
  );
} finally {
  await browser?.close();
  await new Promise((r) => server.close(r));
}
