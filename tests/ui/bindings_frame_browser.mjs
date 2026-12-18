import assert from "node:assert/strict";
import { mkdtempSync, rmSync, existsSync } from "node:fs";
import path from "node:path";
import os from "node:os";
import { spawnSync } from "node:child_process";
import { chromium } from "playwright-core";

const root = process.cwd();
const directory = mkdtempSync(path.join(os.tmpdir(), "ziran-bindings-web-"));
const env = {
  ...process.env,
  HARMONY_DESKTOP_RECOVERY: "0",
  MAKEFLAGS: "-j1",
  JOBS: "1"
};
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
      "tests/ui/bindings_web.tsx",
      "--target",
      "web",
      "-o",
      path.join(directory, "view")
    ],
    { cwd: root, env, encoding: "utf8" }
  );
  assert.equal(build.status, 0, build.stdout + build.stderr);
  browser = await chromium.launch({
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
  async function run(full) {
    const page = await browser.newPage({ viewport: { width: 420, height: 400 } });
    const errors = [];
    page.on("pageerror", (error) => errors.push(error.message));
    await page.addInitScript(() => {
      let next = 0;
      let time = 0;
      const pending = new Map();
      window.requestAnimationFrame = (callback) => {
        pending.set(++next, callback);
        return next;
      };
      window.cancelAnimationFrame = (id) => pending.delete(id);
      window.advanceTestFrame = () => {
        time += 1000 / 60;
        const callbacks = [...pending.values()];
        pending.clear();
        for (const callback of callbacks) {
          callback(time);
        }
      };
    });
    await page.route("http://127.0.0.1/**", (route) => {
      const file = path.join(
        directory,
        path.basename(new URL(route.request().url()).pathname)
      );
      return existsSync(file)
        ? route.fulfill({ path: file })
        : route.fulfill({ status: 404 });
    });
    await page.goto("http://127.0.0.1/view.html");
    try {
      await page.locator("#state").waitFor({ timeout: 10000 });
    } catch (error) {
      throw Error(
        `Fixture failed to mount: ${errors.join("; ")}\n${(await page.locator("body").innerText()).slice(0, 1000)}`,
        { cause: error }
      );
    }
    const result = await page.evaluate((full) => {
      if (full) {
        document.getElementById("full").click();
      }
      document.getElementById("start").click();
      const input = document.getElementById("editor");
      input.focus();
      input.value = "owner text";
      input.dispatchEvent(
        new InputEvent("input", { bubbles: true, inputType: "insertText", data: "owner text" })
      );
      input.setSelectionRange(2, 5);
      const pixels = () => {
        const box = document.getElementById("gauge").getBoundingClientRect();
        const canvas = document.querySelector("canvas");
        const copy = new OffscreenCanvas(Math.ceil(box.width), Math.ceil(box.height));
        const context = copy.getContext("2d");
        const scale = canvas.width / canvas.clientWidth;
        context.drawImage(
          canvas,
          box.left * scale,
          box.top * scale,
          box.width * scale,
          box.height * scale,
          0,
          0,
          copy.width,
          copy.height
        );
        return [...context.getImageData(0, 0, copy.width, copy.height).data].join(",");
      };
      const read = () => {
        const progress = document.getElementById("progress");
        const gauge = document.getElementById("gauge");
        return {
          aria: progress.getAttribute("aria-valuenow"),
          text: progress.getAttribute("aria-valuetext"),
          bars: [...progress.children].map((node) => node.getAttribute("style")),
          gauge: [
            gauge.getAttribute("aria-valuenow"),
            gauge.className,
            gauge.getAttribute("style"),
            gauge.textContent
          ],
          input: [
            input.value,
            input.selectionStart,
            input.selectionEnd,
            document.activeElement === input
          ],
          tick: Number(document.getElementById("state").textContent.split("|")[0]),
          roots: Number(document.getElementById("state").textContent.split("|")[1])
        };
      };
      const before = read();
      window.advanceTestFrame();
      const first = pixels();
      const trace = [read()];
      for (let i = 1; i < 120; i++) {
        window.advanceTestFrame();
        trace.push(read());
      }
      const after = read();
      const repainted = pixels() !== first;
      window.advanceTestFrame();
      const idle = read();
      document.getElementById("action").click();
      window.advanceTestFrame();
      const click = document.getElementById("state").textContent;
      document.getElementById("structure").click();
      const structure = document.getElementById("extra")?.textContent;
      return { before, trace, after, idle, click, structure, repainted };
    }, full);
    assert.deepEqual(errors, []);
    await page.close();
    return result;
  }
  const retained = await run(false);
  const reference = await run(true);
  for (let i = 0; i < 120; i++) {
    const { roots: _retained, ...actual } = retained.trace[i];
    const { roots: _reference, ...expected } = reference.trace[i];
    assert.deepEqual(actual, expected, `Exact frame ${i + 1}`);
    assert.equal(actual.tick, i + 1);
    assert.equal(Number(actual.aria), (i + 1) * 0.137);
    assert.deepEqual(actual.input, ["owner text", 2, 5, true]);
  }
  assert.equal(retained.after.roots, retained.before.roots);
  assert.equal(reference.after.roots - reference.before.roots, 120);
  assert.deepEqual(retained.idle, retained.after);
  assert.equal(retained.click.split("|")[2], "120");
  assert.equal(retained.structure, "Additional content");
  assert.ok(retained.repainted, "bound gauge frames must repaint the canvas");
  console.log(
    "Browser bindings: 120 exact Material progress/meter frames match full rebuilds; zero retained app rebuilds; canvas repaint, ARIA, input selection, click and structure passed"
  );
} finally {
  await browser?.close();
  rmSync(directory, { recursive: true, force: true });
}
