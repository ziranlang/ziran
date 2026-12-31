import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { chromium } from "playwright-core";

const [entry, count, budget = "120000", port] = process.argv.slice(2);
const expected = Number(count);
assert.ok(Number.isSafeInteger(expected) && expected > 0);
// Full clients emit over 81,000 console events. Include synchronous work during
// navigation in the same budget and leave time for browser shutdown.
const timeout = Number(budget);
assert.ok(Number.isSafeInteger(timeout) && timeout > 0);
const directory = path.dirname(entry);
const stem = path.basename(entry);
const server = http.createServer((request, response) => {
  const name = new URL(request.url!, "http://localhost").pathname.slice(1);
  if (path.basename(name) !== name || !name.startsWith(stem)) {
    response.writeHead(404).end();
    return;
  }
  const file = path.join(directory, name);
  if (!fs.statSync(file, { throwIfNoEntry: false })?.isFile()) {
    response.writeHead(404).end();
    return;
  }
  const types: Record<string, string> = {
    ".html": "text/html",
    ".js": "text/javascript",
    ".mjs": "text/javascript",
    ".wasm": "application/wasm"
  };
  response.setHeader(
    "Content-Type",
    types[path.extname(name)] ?? "application/octet-stream"
  );
  fs.createReadStream(file).pipe(response);
});
await new Promise<void>((resolve) => server.listen(0, "127.0.0.1", resolve));
let browser;
try {
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    headless: true,
    args: ["--no-sandbox"]
  });
  const page = await browser.newPage();
  // FileHandle uses the browser filesystem's home for external storage.
  await page.addInitScript((fixturePort) => {
    Object.assign(window, {
      ziranCommandEnvironment: { HOME: "/home/web_user" },
      ziranHttpMetadataOrigin: fixturePort
        ? `http://127.0.0.1:${fixturePort}`
        : undefined
    });
  }, port);
  const errors: string[] = [];
  const output: string[] = [];
  page.on("pageerror", (error: Error) => errors.push(error.message));
  page.on("console", (message) => {
    if (message.type() === "log") {
      output.push(message.text());
    }
  });
  // The web host renders terminal failures in the page. Ordinary stderr
  // (including expected probe diagnostics) alone does not imply failure.
  const failure = page.locator('pre[role="alert"]').first();
  const address = server.address();
  assert.ok(address && typeof address === "object");
  const deadline = Date.now() + timeout;
  await page.goto(`http://127.0.0.1:${address.port}/${stem}.html`, {
    timeout
  });
  while (output.length < expected && errors.length === 0 && Date.now() < deadline) {
    if ((await failure.count()) && output.length < expected) {
      const detail = await failure.textContent({
        timeout: Math.max(1, deadline - Date.now())
      });
      throw new Error(
        `Browser stopped after ${output.length}/${expected} results. ${detail?.slice(-1024)}`
      );
    }
    await page.waitForTimeout(50);
  }
  assert.deepEqual(errors, []);
  assert.equal(output.length, expected, "Incomplete browser results");
  process.stdout.write(output.join("\n") + "\n");
} finally {
  await browser?.close();
  await new Promise<void>((resolve, reject) =>
    server.close((error) => (error ? reject(error) : resolve()))
  );
}
