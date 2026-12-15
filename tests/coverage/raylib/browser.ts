import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import { createRequire } from "node:module";
import path from "node:path";

// Execute the packaged application with its real WebAudio service. Audio
// requires trusted user activation, so hold the entry script until a private
// browser key event has activated the document. No autoplay override is used.
const [root, entry, features] = process.argv.slice(2);
const directory = path.dirname(entry);
const stem = path.basename(entry);
const names = new Set<string>(JSON.parse(fs.readFileSync(features, "utf8")));
const { chromium } = createRequire(path.join(root, "package.json"))("playwright-core");
let release!: () => void;
let requested!: () => void;
const activation = new Promise<void>((resolve) => (release = resolve));
const pending = new Promise<void>((resolve) => (requested = resolve));
const server = http.createServer(async (request, response) => {
  try {
    const name = new URL(request.url!, "http://localhost").pathname.slice(1);
    if (name === "favicon.ico") {
      response.writeHead(204).end();
      return;
    }
    if (
      path.basename(name) !== name ||
      (!name.startsWith(stem + ".") && !name.startsWith(stem + "-"))
    ) {
      response.writeHead(404).end();
      return;
    }
    const file = path.join(directory, name);
    if (!fs.statSync(file, { throwIfNoEntry: false })?.isFile()) {
      response.writeHead(404).end();
      return;
    }
    if (name === stem + ".js") {
      requested();
      await activation;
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
  } catch (error) {
    response.writeHead(500).end(String(error));
  }
});
await new Promise<void>((resolve) => server.listen(0, "127.0.0.1", resolve));
let browser;
try {
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    headless: true,
    args: ["--no-sandbox"]
  });
  // Match the single 1280 x 1024 Xvfb screen used by the reference.
  const page = await browser.newPage({
    viewport: { width: 1280, height: 1024 },
    screen: { width: 1280, height: 1024 }
  });
  if (names.has("SetExitKey")) {
    // The C entry runs synchronously. Dispatch DOM input on the two genuine
    // focus transitions so each event reaches the canvas before the next poll.
    await page.addInitScript(() => {
      let stage = 0;
      document.addEventListener("focusin", (event) => {
        const node = event.target;
        if (!(node instanceof HTMLCanvasElement)) {
          return;
        }
        if (stage === 0 && document.title === "Key test") {
          stage++;
          const dataTransfer = new DataTransfer();
          for (const name of ["one file.txt", "café.png"]) {
            dataTransfer.items.add(new File([], name));
          }
          node.dispatchEvent(new DragEvent("drop", { dataTransfer, cancelable: true }));
          node.dispatchEvent(new MouseEvent("mouseenter"));
          node.dispatchEvent(new KeyboardEvent("keydown", { code: "Escape" }));
          node.dispatchEvent(new KeyboardEvent("keyup", { code: "Escape" }));
          node.blur();
        } else if (stage === 1 && document.title === "Await escape") {
          stage++;
          node.dispatchEvent(new MouseEvent("mouseleave"));
          node.dispatchEvent(new KeyboardEvent("keydown", { code: "KeyA" }));
        }
      });
    });
  }
  const errors: string[] = [];
  let output = "";
  page.on("pageerror", (error: Error) => errors.push(error.message));
  page.on("console", (message: { text(): string }) => {
    const text = message.text();
    if (text.length === 1) {
      output += text;
    } else if (names.has(text.split(" ")[0])) {
      output += text + "\n";
    }
  });
  const address = server.address();
  assert.ok(address && typeof address === "object");
  await page.goto(`http://127.0.0.1:${address.port}/${stem}.html`, {
    waitUntil: "commit"
  });
  await Promise.race([
    pending,
    new Promise((_, reject) =>
      setTimeout(
        () => reject(Error("Browser entry script was not requested")),
        30000
      ).unref()
    )
  ]);
  await page.keyboard.press("Space");
  assert.equal(await page.evaluate(() => navigator.userActivation.hasBeenActive), true);
  release();
  await page.waitForLoadState("load");
  const deadline = Date.now() + 60000;
  const complete = () =>
    output.endsWith("\n") && output.trimEnd().split("\n").length >= names.size;
  while (!complete() && !errors.length && Date.now() < deadline) {
    await page.waitForTimeout(100);
  }
  await page.waitForTimeout(100);
  assert.deepEqual(errors, []);
  assert.ok(complete(), `Incomplete browser observations: ${output.slice(-2000)}`);
  assert.equal(
    output.trimEnd().split("\n").length,
    names.size,
    `Incomplete browser observations: ${output.slice(-2000)}`
  );
  process.stdout.write(output);
} finally {
  release();
  await browser?.close();
  await new Promise<void>((resolve, reject) =>
    server.close((error) => (error ? reject(error) : resolve()))
  );
}
