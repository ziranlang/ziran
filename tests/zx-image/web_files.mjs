// Opens the pages of web_files.py in one Chromium, each in a profile of its own.
//
// Reads lines of JSON { folder, expected } and answers each with a line of JSON
// { folder, wrong }: what is wrong with the page, or nothing.
import { readFileSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { createInterface } from "node:readline";
import { chromium } from "playwright-core";

const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const root = process.argv[2];
const server = createServer((request, response) => {
  const file = path.join(
    root,
    path.normalize(new URL(request.url, "http://x").pathname)
  );
  try {
    const data = readFileSync(file);
    response.setHeader("Content-Type", types[path.extname(file)] ?? "text/plain");
    response.end(data);
  } catch {
    response.writeHead(404).end();
  }
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  // Sound plays without a click, as it does natively.
  args: ["--autoplay-policy=no-user-gesture-required"],
  timeout: 120000
});

async function check({ folder, expected }) {
  const context = await browser.newContext();
  try {
    const page = await context.newPage();
    const lines = [];
    const errors = [];
    page.on("console", (message) => {
      if (message.type() === "log") {
        lines.push(message.text());
      }
    });
    page.on("pageerror", (error) => errors.push(error.stack || String(error)));
    await page.goto(`http://127.0.0.1:${server.address().port}/${folder}/index.html`);
    const end = Date.now() + 40000;
    while (
      !errors.length &&
      lines.join("\n").length < expected.length &&
      Date.now() < end
    ) {
      await new Promise((resolve) => setTimeout(resolve, 20));
    }
    // Nothing may follow.
    await new Promise((resolve) => setTimeout(resolve, 60));
    const printed = lines.join("\n").trimEnd();
    if (errors.length) {
      return errors[0];
    }
    if (printed !== expected) {
      let at = 0;
      while (at < expected.length && printed[at] === expected[at]) {
        at++;
      }
      const show = (text) => JSON.stringify(text.slice(Math.max(0, at - 40), at + 80));
      return `printed ${show(printed)} instead of ${show(expected)}`;
    }
  } catch (error) {
    return String(error);
  } finally {
    await context.close();
  }
}

const waiting = [];
for await (const line of createInterface({ input: process.stdin })) {
  const request = JSON.parse(line);
  waiting.push(
    check(request).then((wrong) =>
      console.log(JSON.stringify({ folder: request.folder, wrong }))
    )
  );
}
await Promise.all(waiting);
await browser.close();
server.close();
