import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { chromium } from "playwright-core";

const [entry, count] = process.argv.slice(2);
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
  const errors: string[] = [];
  const output: string[] = [];
  page.on("pageerror", (error: Error) => errors.push(error.message));
  page.on("console", (message) => {
    if (message.type() === "log") {
      output.push(message.text());
    }
  });
  const address = server.address();
  assert.ok(address && typeof address === "object");
  await page.goto(`http://127.0.0.1:${address.port}/${stem}.html`);
  const deadline = Date.now() + 120000;
  while (
    output.length < Number(count) &&
    errors.length === 0 &&
    Date.now() < deadline
  ) {
    await page.waitForTimeout(50);
  }
  assert.deepEqual(errors, []);
  assert.equal(output.length, Number(count), "Incomplete browser results");
  process.stdout.write(output.join("\n") + "\n");
} finally {
  await browser?.close();
  await new Promise<void>((resolve, reject) =>
    server.close((error) => (error ? reject(error) : resolve()))
  );
}
