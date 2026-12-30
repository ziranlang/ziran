// Run the real cartridge on a new origin, migrate a full-size legacy save
// while it is closed, then verify its replacement after closing it again.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { extname, join } from "node:path";
import { chromium } from "playwright-core";

const root = mkdtempSync(join(tmpdir(), "wasm4-web-"));
const server = createServer((request, response) => {
  const file = new URL(request.url, "http://localhost").pathname.slice(1);
  if (!file) {
    response.writeHead(200, { "Content-Type": "text/html" }).end("<!doctype html>");
    return;
  }
  const types = { ".html": "text/html", ".wasm": "application/wasm" };
  try {
    if (file.includes("/")) {
      throw Error("Unexpected path");
    }
    const bytes = readFileSync(join(root, file));
    response.setHeader("Content-Type", types[extname(file)] ?? "text/javascript");
    response.end(bytes);
  } catch {
    response.writeHead(404).end();
  }
});

async function cartridge(context, origin, migrated) {
  const page = await context.newPage();
  const messages = [];
  page.on("console", (message) => messages.push(message.text()));
  page.on("pageerror", (error) => messages.push(error.message));
  try {
    const saved = page.waitForEvent("console", {
      predicate: (message) => /^W4_SAVE_/.test(message.text()),
      timeout: 30000
    });
    await Promise.all([page.goto(origin + "/index.html"), saved]);
    assert.deepEqual(
      messages.filter((text) => text.startsWith("W4_")),
      [migrated ? "W4_MIGRATION_OK" : "W4_MIGRATION_FAIL", "W4_SAVE_OK"]
    );
  } catch (error) {
    console.error(messages.slice(-10));
    throw error;
  } finally {
    await page.close();
  }
}

// Use the actual IDBFS file created by the first launch. Never create a database
// on a missing mount, or write while the cartridge still owns that filesystem.
async function saveFile(migrate) {
  const mount = "/ziran/libraries/wasm4-provider-test";
  const key = mount + "/save";
  const request = (query) =>
    new Promise((resolve, reject) => {
      query.onsuccess = () => resolve(query.result);
      query.onerror = () => reject(query.error);
    });
  const open = indexedDB.open(mount);
  open.onupgradeneeded = () => open.transaction.abort();
  const db = await request(open);
  try {
    const transaction = db.transaction("FILE_DATA", migrate ? "readwrite" : "readonly");
    const store = transaction.objectStore("FILE_DATA");
    const file = await request(store.get(key));
    const previous = new TextDecoder().decode(file.contents);
    if (migrate) {
      const hex = Array.from({ length: 1024 }, (_, i) =>
        (i % 256).toString(16).padStart(2, "0")
      ).join("");
      file.contents = new TextEncoder().encode(hex);
      file.timestamp = new Date();
      store.put(file, key);
    }
    await new Promise((resolve, reject) => {
      transaction.oncomplete = resolve;
      transaction.onabort = () => reject(transaction.error);
    });
    return previous;
  } finally {
    db.close();
  }
}

let browser;
try {
  execFileSync(
    "build/ziran-compile",
    ["build", "tests/wasm4/main.c", "--target", "web", "-o", join(root, "index")],
    { stdio: "inherit", env: { ...process.env, ZIRAN_ROOT: process.cwd() } }
  );
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const origin = `http://127.0.0.1:${server.address().port}`;
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    args: ["--enable-unsafe-swiftshader"]
  });
  const context = await browser.newContext();
  const files = await context.newPage();
  await files.goto(origin);
  for (const migrated of [false, true]) {
    await cartridge(context, origin, migrated);
    assert.equal(await files.evaluate(saveFile, !migrated), "00ff800141");
  }
  console.log("PASS WASM-4 browser migration, replacement and persistent saves");
} finally {
  await browser?.close();
  server.close();
  rmSync(root, { recursive: true, force: true });
}
