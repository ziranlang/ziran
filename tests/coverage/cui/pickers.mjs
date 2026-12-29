// Direct C ABI fixture. Browser events drive the same renderer as the native test.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium } from "playwright-core";

const start = performance.now();
const root = path.resolve(import.meta.dirname, "../../..");
const moduleDir = path.join(root, "modules/cui");
const { sources } = JSON.parse(fs.readFileSync(path.join(moduleDir, "native.json")));
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "cui-web-"));
const emcc =
  process.env.EMCC ||
  (fs.existsSync(path.join(os.homedir(), "emsdk/upstream/emscripten/emcc"))
    ? path.join(os.homedir(), "emsdk/upstream/emscripten/emcc")
    : "emcc");
let browser, fd;
try {
  execFileSync(
    emcc,
    [
      "-std=gnu99",
      "-O1",
      "-I.",
      path.join(import.meta.dirname, "pickers.c"),
      "engine.c",
      "dates.c",
      "pickers.c",
      ...sources.filter((s) => s.startsWith("upstream/")),
      "-sMODULARIZE",
      "-sEXPORT_NAME=createFixture",
      "-sEXPORTED_RUNTIME_METHODS=HEAPU8",
      "-sALLOW_MEMORY_GROWTH",
      "-o",
      path.join(dir, "fixture.js")
    ],
    { cwd: moduleDir, env: { ...process.env, EMCC_CORES: "1" }, stdio: "inherit" }
  );
  fd = fs.openSync(dir, "r");
  browser = await chromium.launch({
    executablePath:
      process.env.CHROMIUM ||
      execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    env: { ...process.env, TMPDIR: `/proc/${process.pid}/fd/${fd}` }
  });
  const page = await browser.newPage({ viewport: { width: 640, height: 480 } });
  const errors = [];
  page.on("pageerror", (e) => errors.push(e.message));
  await page.route("http://127.0.0.1/**", (route) => {
    const name = new URL(route.request().url()).pathname.slice(1);
    if (name === "fixture.js" || name === "fixture.wasm") {
      return route.fulfill({ path: path.join(dir, name) });
    }
    return route.fulfill({
      contentType: "text/html",
      body: '<body style="margin:0"><canvas width="640" height="480"></canvas><script src="fixture.js"></script>'
    });
  });
  await page.goto("http://127.0.0.1/");
  await page.evaluate(async () => {
    const m = await window.createFixture();
    const canvas = document.querySelector("canvas");
    const ctx = canvas.getContext("2d");
    function render(action = 0, x = 0, y = 0) {
      const p = m._fixture_frame(action, x, y);
      ctx.putImageData(
        new ImageData(
          new Uint8ClampedArray(m.HEAPU8.buffer, p, 640 * 480 * 4),
          640,
          480
        ),
        0,
        0
      );
    }
    window.startPicker = (i) => {
      m._fixture_start(i);
      render();
    };
    window.values = () => [0, 1, 2, 3].map((i) => m._fixture_value(i));
    canvas.onpointerdown = (e) => render(1, e.offsetX, e.offsetY);
    canvas.onpointerup = (e) => {
      render(2, e.offsetX, e.offsetY);
      render();
    };
    const keys = ["Tab", "Enter", "Escape", "ArrowUp", "ArrowDown", "Home", "End", " "];
    window.onkeydown = window.onkeyup = (e) => {
      const key = keys.indexOf(e.key);
      if (key >= 0) {
        e.preventDefault();
        render(e.type === "keydown" ? 3 : 4, key);
      }
    };
  });
  let checks = 0;
  async function check(...expected) {
    assert.deepEqual(await page.evaluate(() => window.values()), expected);
    checks++;
  }
  const init = (i) => page.evaluate((i) => window.startPicker(i), i);
  const click = (x, y) => page.mouse.click(x, y);
  const key = (k) => page.keyboard.press(k);
  const panel = () =>
    page
      .locator("canvas")
      .evaluate(
        (c) =>
          Array.from(c.getContext("2d").getImageData(10, 80, 180, 80).data).filter(
            (x) => x < 180
          ).length
      );
  await init(5);
  await click(260, 213);
  await check(20231231, 0, 0, 1);
  await click(265, 15);
  await click(20, 93);
  await check(20231231, 20240101, 0, 2);
  await init(0);
  await click(472, 93);
  await check(20240301, 0, 0, 1);
  await click(140, 213);
  await check(20240229, 20240301, 0, 2);
  await click(140, 213);
  await key("Enter");
  await check(20240229, 20240229, 0, 4);
  await init(1);
  assert.equal(await panel(), 0);
  await key("Tab");
  await key("Enter");
  assert.ok((await panel()) > 100);
  await click(148, 283);
  await check(20240229, 0, 0, 1);
  await click(480, 163);
  await check(20240229, 20240301, 0, 2);
  assert.equal(await panel(), 0);
  await init(2);
  await key("Tab");
  await key("Enter");
  await key("ArrowUp");
  await check(20240201, 20240202, 2359, 0);
  await key("Home");
  await key("ArrowDown");
  await check(20240201, 20240202, 59, 1);
  await key("End");
  await click(108, 143);
  await click(108, 85);
  await check(20240201, 20240202, 2356, 3);
  await key("Escape");
  assert.equal(await panel(), 0);
  await init(3);
  await click(90, 38);
  await click(175, 113);
  await check(20240201, 20240202, 1200, 1);
  await click(108, 85);
  await click(175, 113);
  await check(20240201, 20240202, 15, 3);
  assert.deepEqual(errors, []);
  console.log(
    `${checks} picker state checks and 4 pixel checks passed in ${(performance.now() - start).toFixed(3)} ms including Wasm build`
  );
} finally {
  await browser?.close();
  if (fd !== undefined) {
    fs.closeSync(fd);
  }
  fs.rmSync(dir, { recursive: true });
}
