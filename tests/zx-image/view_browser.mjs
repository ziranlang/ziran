// Opens view-browser and checks CSS media queries, also when a preference or the
// window size changes on the open page, and the files dropped on it.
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
  const context = await browser.newContext({
    colorScheme: "dark",
    reducedMotion: "reduce",
    deviceScaleFactor: 2
  });
  const page = await context.newPage();
  // The dropped-file provider needs the host API, not a second verified graph.
  await page.addInitScript(() => {
    const instantiate = WebAssembly.instantiate;
    window.graphReaders = 0;
    WebAssembly.instantiate = async (...args) => {
      const result = await instantiate(...args);
      if ((result.instance ?? result).exports.read_graph) {
        window.graphReaders++;
      }
      return result;
    };
  });
  const lines = [];
  const failures = [];
  page.on("console", (message) =>
    (message.type() === "error" ? failures : lines).push(...message.text().split("\n"))
  );
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  const expectReport = async (wide, files) => {
    const wanted = "report " + JSON.stringify([wide, files]);
    const deadline = Date.now() + 30000;
    while (!lines.includes(wanted)) {
      assert.deepEqual(failures, []);
      assert(Date.now() < deadline, `no ${wanted} in: ${lines.join(" | ")}`);
      await page.waitForTimeout(20);
    }
    lines.length = 0;
  };
  await page.goto("http://127.0.0.1/index.html");
  await expectReport(["dark", "still", "mouse", "sharp"], []);
  assert.equal(await page.evaluate(() => window.graphReaders), 0);
  // Browsers ignore integrity on the preload hint, so the fetch checks the image.
  assert.match(
    fs.readFileSync(path.join(directory, "index.js"), "utf8"),
    /integrity:\s*["'`]sha256-/
  );
  await page.emulateMedia({ colorScheme: "light" });
  await expectReport(["still", "mouse", "sharp"], []);
  await page.setViewportSize({ width: 390, height: 800 });
  await expectReport(["still", "mouse", "sharp", "narrow"], []);
  await page.setViewportSize({ width: 900, height: 800 });
  await expectReport(["still", "mouse", "sharp"], []);

  const accepted = await page.evaluate(() => {
    const dataTransfer = new DataTransfer();
    dataTransfer.items.add(new File(["first"], "one.txt"));
    dataTransfer.items.add(new File(["zwei ü"], "two ü.txt"));
    const send = (name) =>
      document
        .querySelector("#ziran-ui")
        .dispatchEvent(
          new DragEvent(name, { bubbles: true, cancelable: true, dataTransfer })
        );
    // The browser opens the file itself unless the page cancels both events.
    return [!send("dragover"), !send("drop")];
  });
  assert.deepEqual(accepted, [true, true]);
  await expectReport(
    ["still", "mouse", "sharp"],
    ["one.txt: first", "two ü.txt: zwei ü"]
  );
  assert.deepEqual(failures, []);
} finally {
  await browser.close();
}
