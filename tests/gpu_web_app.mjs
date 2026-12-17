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

function instrument() {
  const counts = { calls: 0, frames: 0 };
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
      const result = original.apply(this, args);
      if (name === "getError") {
        const width = this.drawingBufferWidth,
          height = this.drawingBufferHeight;
        const pixels = new Uint8Array(width * height * 4);
        raw.readPixels.call(
          this,
          0,
          0,
          width,
          height,
          this.RGBA,
          this.UNSIGNED_BYTE,
          pixels
        );
        counts.frames++;
        globalThis.ziranFrame = { width, height, pixels };
      }
      return result;
    };
  }
  globalThis.ziranCounts = counts;
}

try {
  execFileSync(
    path.join(root, "ziran"),
    ["build", "examples/counter.tsx", "--target", "web", "-o", stem],
    {
      cwd: root,
      stdio: ["ignore", "ignore", "inherit"],
      env: { ...process.env, EMCC_CORES: "4" }
    }
  );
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
    await page.waitForFunction(() => globalThis.ziranCounts?.frames > 0, null, {
      timeout: 30000
    });
    const scan = () =>
      page.evaluate(() => {
        const { width, height, pixels } = globalThis.ziranFrame;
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
          elements: document.body.querySelectorAll("*").length,
          frames: globalThis.ziranCounts.frames
        };
      });
    const first = await scan();
    assert.deepEqual(failures, []);
    assert.equal(first.canvases, 1);
    assert.equal(first.elements, 1, "views must not mount DOM elements");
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
    await page.mouse.click((left + right) / 2, (top + bottom) / 2);
    await page.waitForFunction(
      (frames) => globalThis.ziranCounts.frames > frames,
      first.frames
    );
    const second = await scan();
    assert.deepEqual(failures, []);
    assert.notEqual(
      second.digest,
      first.digest,
      "the count text must redraw after a click"
    );
    console.log(
      `gpu_web_app: counter ran through C zx_ui and WebGL 2 (${first.width}x${first.height}), idle frames made no WebGL calls, a click redrew the count`
    );
  } finally {
    await browser.close();
  }
} finally {
  fs.rmSync(output, { recursive: true, force: true });
}
