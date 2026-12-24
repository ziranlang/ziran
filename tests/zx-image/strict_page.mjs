// A page whose Content-Security-Policy forbids WebAssembly says so in the page, and
// runs once the policy allows it. usage: strict_page.mjs [ZIRAN_COMPILE]
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const compiler = process.argv[2] ?? path.join(root, "build/ziran-compile");
const inside = process.argv[2] === "--pages";
const folder = inside ? process.argv[3] : mkdtempSync(path.join(root, "build/strict-"));
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm",
  ".zx": "application/zx"
};
let policy = "";
const server = createServer((request, response) => {
  const file = path.join(folder, path.basename(request.url));
  response.setHeader("Content-Type", types[path.extname(file)] ?? "text/plain");
  response.setHeader("Content-Security-Policy", policy);
  // Browsers also ask for an icon, which this page has not.
  response.end(existsSync(file) ? readFileSync(file) : "");
});
let browser;
try {
  if (!inside) {
    writeFileSync(path.join(folder, "page.js"), 'console.log("started");\n');
    execFileSync(
      compiler,
      ["build", "page.js", "--target", "web", "-o", path.join(folder, "page")],
      { cwd: folder, env: { ...process.env, ZIRAN_ROOT: root } }
    );
    const command = ["node", fileURLToPath(import.meta.url), "--pages", folder];
    execFileSync(path.join(root, "tools/private-app"), command, { stdio: "inherit" });
  } else {
    await checkPage();
  }
} finally {
  await browser?.close();
  server.close();
  if (!inside) {
    rmSync(folder, { recursive: true, force: true });
  }
}

async function checkPage() {
  await new Promise((ready) => server.listen(0, "127.0.0.1", ready));
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
  });
  const address = `http://127.0.0.1:${server.address().port}/page.html`;
  const page = await browser.newPage();

  // Mobile Chrome restricts synchronous Wasm compilation and instantiation
  // on the main thread. The browser entry must await both reader operations.
  await page.addInitScript(() => {
    for (const name of ["Module", "Instance"]) {
      WebAssembly[name] = new Proxy(WebAssembly[name], {
        construct(target, args) {
          if (name === "Instance" || args[0].byteLength > 4096) {
            throw new RangeError("Synchronous WebAssembly." + name);
          }
          return Reflect.construct(target, args);
        }
      });
    }
  });
  const printed = [];
  page.on("console", (message) => printed.push(message.text()));
  const modules = () =>
    page.evaluate(async () => {
      // The smallest module there is, as the engine makes them for busy functions.
      const bytes = Uint8Array.of(0, 97, 115, 109, 1, 0, 0, 0);
      try {
        await WebAssembly.instantiate(bytes);
        return "allowed";
      } catch (error) {
        return error.name;
      }
    });

  policy = "script-src 'self'";
  await page.goto(address);
  const alert = await page.locator("[role=alert]").textContent({ timeout: 20000 });
  assert.match(alert, /Content-Security-Policy.*Add 'wasm-unsafe-eval' to script-src/);

  // The policy stops the engine itself, not only what it translates.
  assert(!printed.includes("started"));
  assert.equal(await modules(), "CompileError");

  policy = "script-src 'self' 'wasm-unsafe-eval'";
  const started = page.waitForEvent("console", {
    predicate: (message) => message.text() === "started",
    timeout: 20000
  });
  await page.goto(address);
  await started;
  assert.equal(await page.locator("[role=alert]").count(), 0);
  assert.equal(await modules(), "allowed");
  console.log("PASS a page that forbids WebAssembly says so");
}
