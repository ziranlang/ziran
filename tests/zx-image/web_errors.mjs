// A page shows the kind of an error that nothing catches, and timers go on after one.
//
// usage: web_errors.mjs [COMPILER]
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const compiler = process.argv[2] ?? path.join(root, "build/ziran-compile");
const programs = {
  timers: `for (let i = 0; i < 6; i++) {
    setTimeout(() => {
      if (i % 2) throw new RangeError("wrong " + i);
      console.log(i);
    });
  }
  setTimeout(() => { throw "text"; });
  setTimeout(() => console.log("end"), 20);`,
  start: 'console.log("end"); throw new TypeError("no start");'
};
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const folder = mkdtempSync(path.join(tmpdir(), "errors-"));
const server = createServer((request, response) => {
  const file = path.join(folder, path.basename(request.url));
  response.setHeader("Content-Type", types[path.extname(file)] ?? "text/plain");
  response.end(existsSync(file) ? readFileSync(file) : "");
});
let browser;

async function run(name) {
  const lines = [];
  const errors = [];
  const page = await browser.newPage();
  page.on("pageerror", (error) => errors.push(String(error)));
  const ended = new Promise((resolve) =>
    page.on("console", (message) => {
      if (message.type() === "log") {
        lines.push(message.text());
      }
      if (message.text() === "end") {
        resolve();
      }
    })
  );
  await page.goto(`http://127.0.0.1:${server.address().port}/${name}.html`);
  await ended;
  return { lines, errors, page };
}

try {
  for (const [name, source] of Object.entries(programs)) {
    writeFileSync(path.join(folder, `${name}-source.js`), source);
    execFileSync(
      compiler,
      ["build", `${name}-source.js`, "--target", "web", "-o", path.join(folder, name)],
      { cwd: folder, env: { ...process.env, ZIRAN_ROOT: root } }
    );
  }
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  browser = await chromium.launch({ executablePath: "/usr/bin/chromium" });

  const timers = await run("timers");
  assert.deepEqual(timers.lines, ["0", "2", "4", "end"]);
  assert.deepEqual(timers.errors, [
    "RangeError: wrong 1",
    "RangeError: wrong 3",
    "RangeError: wrong 5",
    "Error: text"
  ]);
  const { page } = await run("start");
  const alert = await page.locator("[role=alert]").textContent({ timeout: 20000 });
  assert.equal(alert, "TypeError: no start");
  console.log("PASS uncaught errors in a page");
} finally {
  await browser?.close();
  server.close();
  rmSync(folder, { recursive: true, force: true });
}
