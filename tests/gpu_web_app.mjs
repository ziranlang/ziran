import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const output = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-gpu-app-"));
const stem = path.join(output, "counter");

// Counts what the page asks of WebGL. ziranPicture reads what it has drawn, without
// being counted.
function instrument() {
  const counts = { calls: 0, draws: 0, buttonWidths: 0 };
  const context = OffscreenCanvasRenderingContext2D.prototype;
  const measure = context.measureText;
  context.measureText = function (text) {
    // The layout context is 1x1. A separate canvas measures the painted glyphs.
    if (text === "+1" && this.canvas.width === 1 && this.canvas.height === 1) {
      counts.buttonWidths++;
    }
    return measure.call(this, text);
  };
  const raw = {};
  const proto = WebGL2RenderingContext.prototype;
  for (const name of Object.getOwnPropertyNames(proto)) {
    const descriptor = Object.getOwnPropertyDescriptor(proto, name);
    if (name === "constructor" || typeof descriptor.value !== "function") {
      continue;
    }
    const original = descriptor.value;
    raw[name] = original;
    proto[name] = function (...args) {
      counts.calls++;
      counts.draws += name.startsWith("draw");
      return original.apply(this, args);
    };
  }
  globalThis.ziranCounts = counts;
  globalThis.ziranPicture = () => {
    const gl = document.querySelector("canvas").getContext("webgl2");
    const width = gl.drawingBufferWidth,
      height = gl.drawingBufferHeight;
    const pixels = new Uint8Array(width * height * 4);
    raw.bindFramebuffer.call(gl, gl.READ_FRAMEBUFFER, null);
    raw.readPixels.call(gl, 0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    return { width, height, pixels };
  };
}

try {
  for (const [source, target] of [
    ["examples/counter/main.tsx", stem],
    ["tests/gpu_web_timer.tsx", path.join(output, "timer")]
  ]) {
    execFileSync(
      path.join(root, "ziran"),
      ["build", source, "--target", "web", "-o", target],
      {
        cwd: root,
        stdio: ["ignore", "ignore", "inherit"],
        env: { ...process.env, EMCC_CORES: "4" }
      }
    );
  }
  const browser = await chromium.launch({
    headless: true,
    executablePath:
      process.env.CHROMIUM ??
      execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
  });
  try {
    const page = await browser.newPage({ viewport: { width: 320, height: 200 } });
    const failures = [];
    page.on("pageerror", (error) => failures.push(error.message));
    page.on("console", (message) => {
      if (message.type() === "error") {
        failures.push(message.text());
      }
    });
    const types = {
      ".html": "text/html",
      ".js": "text/javascript",
      ".mjs": "text/javascript",
      ".wasm": "application/wasm",
      ".zx": "application/octet-stream"
    };
    await page.route("http://127.0.0.1/**", (route) => {
      const name = path.basename(new URL(route.request().url()).pathname);
      const file = path.join(output, name);
      if (!fs.existsSync(file)) {
        return route.abort();
      }
      return route.fulfill({ path: file, contentType: types[path.extname(name)] });
    });
    await page.addInitScript(instrument);
    await page.goto("http://127.0.0.1/counter.html");
    await page.waitForFunction(() => globalThis.ziranCounts?.draws > 0, null, {
      timeout: 30000
    });
    const scan = () =>
      page.evaluate(() => {
        const { width, height, pixels } = globalThis.ziranPicture();
        const at = (x, y) => {
          const i = ((height - 1 - y) * width + x) * 4;
          return [pixels[i], pixels[i + 1], pixels[i + 2]];
        };
        let left = width,
          top = height,
          right = -1,
          bottom = -1,
          ink = 0;
        for (let y = 0; y < height; y++) {
          let run = 0;
          for (let x = 0; x < width; x++) {
            const [r, g, b] = at(x, y);
            run =
              r > 40 && r < 80 && Math.abs(r - g) < 4 && Math.abs(r - b) < 4
                ? run + 1
                : 0;
            if (run >= 12) {
              left = Math.min(left, x - run + 1);
              right = Math.max(right, x);
              top = Math.min(top, y);
              bottom = Math.max(bottom, y);
            }
          }
        }
        const text = [];
        for (let y = 0; y < (top < height ? top : height); y++) {
          for (let x = 0; x < width; x++) {
            const [r, g, b] = at(x, y);
            ink += r > 128 && g > 128 && b > 128;
            text.push(r);
          }
        }
        return {
          width,
          height,
          background: at(2, 2),
          button: right >= 0 ? { left, top, right, bottom } : undefined,
          ink,
          digest:
            text.join(",").length +
            ":" +
            text.reduce((a, v, i) => (a + v * (i + 1)) % 1000003, 0),
          canvases: document.querySelectorAll("canvas").length,
          elements: [...document.body.children].map((e) => e.localName).join(","),
          painted: [...document.querySelectorAll("[data-ziran-node]")].filter(
            (node) => getComputedStyle(node).opacity !== "0"
          ).length,
          nodes: document.querySelectorAll(
            "body[data-ziran-semantics] > [data-ziran-node]"
          ).length,
          count: document.querySelector("[data-ziran-semantics] p")?.textContent,
          draws: globalThis.ziranCounts.draws
        };
      });
    const first = await scan();
    assert.deepEqual(failures, []);
    assert.equal(first.canvases, 1);
    assert.equal(
      first.elements,
      "div,canvas",
      "a view mounts only its semantics and canvas"
    );
    assert.equal(first.nodes, 1, "the body holds the semantics");
    assert.equal(first.painted, 0, "the semantics must not paint");
    assert.equal(first.count, "count: 0");
    assert.deepEqual(first.background, [16, 16, 16]);
    assert.ok(first.button, "button face drawn");
    assert.ok(first.ink > 20, `count text ink: ${first.ink}`);
    await page.waitForTimeout(400);
    const calls = await page.evaluate(() => globalThis.ziranCounts.calls);
    await page.waitForTimeout(600);
    assert.equal(
      await page.evaluate(() => globalThis.ziranCounts.calls),
      calls,
      "an idle view must not call WebGL"
    );
    const { left, top, right, bottom } = first.button;
    const cursorAt = (x, y) =>
      page.evaluate(
        ([x, y]) => getComputedStyle(document.elementFromPoint(x, y)).cursor,
        [x, y]
      );
    const x = (left + right) / 2,
      y = (top + bottom) / 2;
    await page.mouse.move(x, y);
    assert.equal(await cursorAt(x, y), "pointer", "hand over the semantic button");
    await page.mouse.move(2, 2);
    assert.equal(await cursorAt(2, 2), "default", "leave clears the hand");
    await page.mouse.click(x, y);
    await page.waitForFunction(
      (draws) => globalThis.ziranCounts.draws > draws,
      first.draws
    );
    const second = await scan();
    assert.deepEqual(failures, []);
    assert.notEqual(
      second.digest,
      first.digest,
      "the count text must redraw after a click"
    );
    assert.equal(second.count, "count: 1", "semantics follow the C tree");
    assert.equal(await cursorAt(x, y), "pointer", "hand remains after activation");
    await page.locator("[data-ziran-semantics] button").click();
    await page.waitForFunction(
      () =>
        document.querySelector("[data-ziran-semantics] p")?.textContent === "count: 2"
    );
    await page.evaluate(() => {
      const button = document.querySelector("[data-ziran-semantics] button");
      button.dispatchEvent(
        new PointerEvent("click", { bubbles: true, detail: 0, pointerType: "touch" })
      );
    });
    assert.equal((await scan()).count, "count: 2", "touch click must not fire twice");
    await page.evaluate(() =>
      document.querySelector("[data-ziran-semantics] button").click()
    );
    await page.waitForFunction(
      () =>
        document.querySelector("[data-ziran-semantics] p")?.textContent === "count: 3"
    );
    const third = await scan();
    const widths = await page.evaluate(() => globalThis.ziranCounts.buttonWidths);
    assert.ok(widths > 0 && widths <= 2, `unchanged button measured ${widths} times`);
    assert.notEqual(third.digest, second.digest, "assistive activation must redraw");
    assert.deepEqual(failures, []);
    const timer = await browser.newPage({ viewport: { width: 240, height: 80 } });
    const timerFailures = [];
    timer.on("pageerror", (error) => timerFailures.push(error.message));
    await timer.route("http://127.0.0.1/**", (route) => {
      const name = path.basename(new URL(route.request().url()).pathname);
      const file = path.join(output, name);
      return fs.existsSync(file)
        ? route.fulfill({ path: file, contentType: types[path.extname(name)] })
        : route.abort();
    });
    await timer.addInitScript(instrument);
    await timer.goto("http://127.0.0.1/timer.html");
    await timer.waitForFunction(() => globalThis.ziranCounts?.draws > 0, null, {
      timeout: 30000
    });
    const digest = () =>
      timer.evaluate(() => {
        const { pixels } = globalThis.ziranPicture();
        let sum = 0;
        for (let i = 0; i < pixels.length; i += 4) {
          sum = (sum * 31 + pixels[i]) % 1000003;
        }
        return sum;
      });
    const box = () =>
      timer.evaluate(() => {
        const { height, width, pixels } = globalThis.ziranPicture();
        const i = ((height - 1 - 10) * width + 10) * 4;
        return [pixels[i], pixels[i + 1], pixels[i + 2]];
      });
    const before = await digest();
    const waiting = await box();
    await timer.waitForTimeout(1200);
    assert.deepEqual(timerFailures, []);
    assert.deepEqual(
      waiting,
      [255, 0, 0],
      "the timer has not fired at the first frame"
    );
    assert.deepEqual(
      await box(),
      [0, 255, 0],
      "the module-init timer must redraw the view"
    );
    assert.notEqual(await digest(), before);
    console.log(
      `gpu_web_app: counter ran through C zx_ui and WebGL 2 (${first.width}x${first.height}), idle frames made no WebGL calls, a click redrew the count, the semantics layer tracked it and activated the button through the pointer and assistive paths, and an async view's module-init timer redrew without input`
    );
  } finally {
    await browser.close();
  }
} finally {
  fs.rmSync(output, { recursive: true, force: true });
}
