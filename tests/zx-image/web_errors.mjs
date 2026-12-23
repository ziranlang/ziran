// A page shows the kind of an error that nothing catches, and timers go on after one.
//
// usage: web_errors.mjs [COMPILER]
//
// The browser runs in tools/private-app, which sees no compiler for C. So the pages are
// built before, and web_errors.mjs --pages DIRECTORY opens them there.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const programs = {
  timers: `for (let i = 0; i < 6; i++) {
    setTimeout(() => {
      if (i % 2) throw new RangeError("wrong " + i);
      console.log(i);
    });
  }
  setTimeout(() => { throw "text"; });
  setTimeout(() => console.log("end"), 20);`,
  start: 'console.log("end"); throw new TypeError("no start");',
  thrown:
    'console.log("end");\nconst odd = { message: "no error", code: 3 };\nthrow odd;'
};
// Programs of other languages, with the functions and lines that their traces name.
const languages = {
  "lines.lua": ["depth 3", "depth 5", "depth 5", "main chunk 10"],
  "lines.py": ["get 12", "main 24"]
};
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const inside = process.argv[2] === "--pages";
const folder = inside ? process.argv[3] : mkdtempSync(path.join(root, "build/errors-"));
const server = createServer((request, response) => {
  const file = path.join(folder, path.basename(request.url));
  response.setHeader("Content-Type", types[path.extname(file)] ?? "text/plain");
  response.end(existsSync(file) ? readFileSync(file) : "");
});
let browser;

async function run(name) {
  const lines = [];
  const errors = [];
  const traces = [];
  const page = await browser.newPage();
  page.on("pageerror", (error) => {
    errors.push(String(error));
    traces.push(error.stack);
  });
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
  return { lines, errors, traces, page };
}

function build() {
  const compiler = path.resolve(
    process.argv[2] ?? path.join(root, "build/ziran-compile")
  );
  const options = { cwd: folder, env: { ...process.env, ZIRAN_ROOT: root } };
  const page = (source, name) =>
    execFileSync(
      compiler,
      ["build", source, "--target", "web", "-o", path.join(folder, name)],
      options
    );
  for (const [name, source] of Object.entries(programs)) {
    writeFileSync(path.join(folder, `${name}-source.js`), source);
    page(`${name}-source.js`, name);
  }
  for (const name of Object.keys(languages)) {
    page(path.join(root, "tests/compiler/source_lines", name), name);
  }
}

async function check() {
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
  for (const [name, text, line] of [
    ["start", "TypeError: no start", 1],
    ["thrown", "Error: no error", 3]
  ]) {
    const { errors, traces, page } = await run(name);
    const alert = await page.locator("[role=alert]").textContent({ timeout: 20000 });
    const trace = `\n    at <init> (${name}-source:${line})`;
    assert.equal(alert, `${text}\nstack traceback:${trace}`);
    assert.deepEqual(errors, [text]);
    assert.ok(traces[0].includes(trace), traces[0]);
  }
  for (const [name, places] of Object.entries(languages)) {
    const page = await browser.newPage();
    const failed = page.waitForEvent("pageerror");
    await page.goto(`http://127.0.0.1:${server.address().port}/${name}.html`);
    const { stack } = await failed;
    const found = [...stack.matchAll(/^ {4}at (.*) \([^\s,]+:(\d+)\)$/gm)];
    assert.deepEqual(
      found.map(([, at, line]) => `${at} ${line}`),
      places,
      stack
    );
  }
  console.log("PASS uncaught errors in a page");
}

try {
  if (inside) {
    await check();
  } else {
    build();
    const command = ["node", fileURLToPath(import.meta.url), "--pages", folder];
    execFileSync(path.join(root, "tools/private-app"), command, { stdio: "inherit" });
  }
} finally {
  await browser?.close();
  if (!inside) {
    rmSync(folder, { recursive: true, force: true });
  }
  server.close();
}
