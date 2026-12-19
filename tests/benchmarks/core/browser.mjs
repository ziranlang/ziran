import { chromium } from "playwright-core";
import { createServer } from "node:http";
import { existsSync, readFileSync } from "node:fs";
import { join, extname } from "node:path";
import assert from "node:assert/strict";

const [, , directory, ...names] = process.argv;
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm",
  ".zx": "application/octet-stream"
};
/* Names a web build emits for one client stem: the base trio plus the native
   module artifacts that appear when the image carries native providers. */
const clientFiles =
  /^(client(-web)?\.(html|js|zx)|client\.wasm|client-native-module\.mjs|client-(guest|service-[a-z0-9-]{0,62})\.(js|wasm))$/;
const server = createServer((req, res) => {
  if (req.url === "/favicon.ico") {
    res.writeHead(204).end();
    return;
  }
  const file = req.url.slice(1);
  const artifact = file.match(/^[a-z]+\/(.+)$/)?.[1];
  if (!artifact || !clientFiles.test(artifact) || !existsSync(join(directory, file))) {
    res.writeHead(404).end();
    return;
  }
  res.setHeader("Content-Type", types[extname(file)]);
  res.end(readFileSync(join(directory, file)));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
try {
  const browser = await chromium.launch({
    executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
  });
  try {
    for (const name of names) {
      const page = await browser.newPage();
      const expected = readFileSync(join(directory, name + ".txt"), "utf8").trimEnd();
      const errors = [],
        lines = [];
      page.on("pageerror", (e) => errors.push(e.message));
      page.on("console", (m) => {
        if (m.type() === "error") {
          errors.push(m.text());
        }
        if (m.type() === "log") {
          lines.push(m.text());
        }
      });
      await page.goto(`http://127.0.0.1:${server.address().port}/${name}/client.html`);
      for (
        let i = 0;
        i < 300 && !errors.length && lines.join("\n").length < expected.length;
        i++
      ) {
        await page.waitForTimeout(50);
      }
      assert.deepEqual(errors, [], name);
      assert.equal(lines.join("\n").trimEnd(), expected, name);
      await page.close();
    }
    console.log(browser.version());
  } finally {
    await browser.close();
  }
} finally {
  server.close();
}
