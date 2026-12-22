// Open a built page in headless Chromium and answer its dialogs in order.
// Prints the questions, the console output and the page's text as JSON.
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [root, script] = process.argv.slice(2);
const answers = JSON.parse(script);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const server = http.createServer((request, response) => {
  const file = path.join(root, path.basename(request.url));
  if (!fs.existsSync(file) || !fs.statSync(file).isFile()) {
    response.writeHead(request.url === "/favicon.ico" ? 204 : 404).end();
    return;
  }
  response.setHeader(
    "Content-Type",
    types[path.extname(file)] ?? "application/octet-stream"
  );
  response.end(fs.readFileSync(file));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium"
});
try {
  const page = await browser.newPage();
  const questions = [];
  const lines = [];
  page.on("console", (message) => {
    if (message.type() === "log") {
      lines.push(message.text());
    }
  });
  page.on("dialog", (dialog) => {
    questions.push(dialog.message());
    const answer = answers.shift();
    return answer == null ? dialog.dismiss() : dialog.accept(answer);
  });
  await page.goto(`http://127.0.0.1:${server.address().port}/index.html`);
  for (let i = 0; i < 300 && answers.length; i++) {
    await page.waitForTimeout(50);
  }
  // Leave time for an unexpected question and for the last output.
  await page.waitForTimeout(500);
  console.log(
    JSON.stringify({
      questions,
      console: lines.join("\n"),
      page: await page.evaluate(() => document.body.innerText)
    })
  );
} finally {
  await browser.close();
  server.close();
}
