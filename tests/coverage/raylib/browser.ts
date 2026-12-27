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
const opened: string[] = [];
const server = http.createServer(async (request, response) => {
  try {
    const name = new URL(request.url!, "http://localhost").pathname.slice(1);
    if (name === "open") {
      opened.push(request.url!);
      response
        .writeHead(200, { "Content-Type": "text/html" })
        .end("<title>Opened</title>");
      return;
    }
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
  const namedDisplay = names.has("GetMonitorName");
  const clipboard = names.has("SetClipboardText");
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    headless: true,
    args: [
      "--no-sandbox",
      ...(namedDisplay
        ? ["--screen-info={1280x1024 label='screen'}", "--window-size=1280,1024"]
        : [])
    ]
  });
  // Match the private Xvfb screen of each reference program.
  const borderless = names.has("ToggleBorderlessWindowed");
  const size =
    names.has("MaximizeWindow") || borderless
      ? { width: 480, height: 320 }
      : { width: 1280, height: 1024 };
  // Viewport emulation masks the native headless display's label.
  const page = await browser.newPage(
    namedDisplay ? { viewport: null } : { viewport: size, screen: size }
  );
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
          for (const digit of location.port) {
            node.dispatchEvent(new KeyboardEvent("keydown", { code: "Digit" + digit }));
            node.dispatchEvent(new KeyboardEvent("keyup", { code: "Digit" + digit }));
          }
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
  const failed = new Promise<never>((_, reject) => {
    page.on("pageerror", (error: Error) => {
      errors.push(error.message);
      reject(error);
    });
  });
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
  const origin = `http://127.0.0.1:${address.port}`;
  if (names.has("denied")) {
    await page.context().grantPermissions([], { origin });
  }
  if (clipboard) {
    await page
      .context()
      .grantPermissions(["clipboard-read", "clipboard-write"], { origin });
  }
  if (namedDisplay) {
    const session = await page.context().newCDPSession(page);
    const { targetInfo } = await session.send("Target.getTargetInfo");
    await session.send("Browser.setPermission", {
      permission: { name: "window-management" },
      setting: "granted",
      origin,
      browserContextId: targetInfo.browserContextId
    });
    // Closing the CDP session revokes its permission override. The browser
    // closes it when the test finishes.
  }
  await Promise.race([
    failed,
    page.goto(`${origin}/${stem}.html`, {
      waitUntil: "commit"
    })
  ]);
  await Promise.race([
    pending,
    failed,
    new Promise((_, reject) =>
      setTimeout(
        () => reject(Error("Browser entry script was not requested")),
        30000
      ).unref()
    )
  ]);
  if (namedDisplay) {
    const label = await page.evaluate(async () => {
      const manager = window as Window & {
        getScreenDetails(): Promise<{ currentScreen: { label: string } }>;
      };
      return (await manager.getScreenDetails()).currentScreen.label;
    });
    assert.equal(label, "screen");
  }
  await page.keyboard.press("Space");
  assert.equal(await page.evaluate(() => navigator.userActivation.hasBeenActive), true);
  if (names.has("denied")) {
    assert.equal(
      await page.evaluate(
        async () =>
          (
            await navigator.permissions.query({
              name: "clipboard-read" as PermissionName
            })
          ).state
      ),
      "denied"
    );
  }
  if (names.has("GetClipboardImage")) {
    await page.evaluate(async () => {
      const node = document.createElement("canvas");
      node.width = 2;
      node.height = 1;
      const rgba = new Uint8ClampedArray([1, 73, 159, 255, 255, 0, 255, 128]);
      node.getContext("2d")!.putImageData(new ImageData(rgba, 2, 1), 0, 0);
      const blob = await new Promise<Blob>((resolve, reject) =>
        node.toBlob(
          (value) => (value ? resolve(value) : reject(Error("PNG encode failed"))),
          "image/png"
        )
      );
      await navigator.clipboard.write([new ClipboardItem({ "image/png": blob })]);
    });
  }
  // Register the popup before releasing the entry. Observe page errors while
  // waiting for input and navigation so timeouts cannot mask a guest failure.
  const navigation = names.has("OpenURL")
    ? page.context().waitForEvent("page", { timeout: 15000 })
    : undefined;
  const timeout = stem === "graphics" ? 540000 : 60000;
  async function load() {
    release();
    if (names.has("EnableEventWaiting")) {
      await page.waitForFunction(() => document.title === "Await B", undefined, {
        timeout: 15000
      });
      await page.evaluate(() =>
        navigator.clipboard.writeText("External ▲ 😀\nline two")
      );
      await page.waitForTimeout(400);
      await page.keyboard.down("b");
    }
    // Offscreen graphics can run synchronously for minutes during page load.
    await page.waitForLoadState("load", { timeout });
  }
  const [target] = await Promise.race([failed, Promise.all([navigation, load()])]);
  if (navigation) {
    await target.waitForLoadState("load");
    assert.equal(await target.title(), "Opened");
    assert.equal(await target.evaluate(() => window.opener === null), true);
    assert.equal(opened.length, 1);
    assert.equal(target.url(), `http://127.0.0.1:${address.port}${opened[0]}`);
  }
  if (clipboard) {
    await page.bringToFront();
    const observed = await page.evaluate(() => navigator.clipboard.readText());
    assert.ok(observed.length, "Expected nonempty clipboard text");
    output += `SetClipboardText ${Buffer.from(observed).toString("hex")}\n`;
  }
  if (navigation) {
    output += `OpenURL ${opened[0]}\n`;
  }
  const deadline = Date.now() + timeout;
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
  if (names.has("ToggleFullscreen") || borderless) {
    // A request is not evidence of a transition. Inspect the real fullscreen
    // element and independently read its drawing buffer after the C entry yields.
    const pendingLine = borderless
      ? /^(ToggleBorderlessWindowed [01] \d+ \d+) pending$/m
      : /^(ToggleFullscreen [01]) pending$/m;
    assert.match(output, pendingLine);
    await page.waitForFunction(
      () => document.fullscreenElement instanceof HTMLCanvasElement
    );
    await page.evaluate(
      () =>
        new Promise<void>((resolve) =>
          requestAnimationFrame(() => requestAnimationFrame(() => resolve()))
        )
    );
    const state = await page.evaluate((borderless: boolean) => {
      const canvas = document.fullscreenElement;
      if (!(canvas instanceof HTMLCanvasElement)) {
        throw Error("Canvas left fullscreen before observation");
      }
      const rect = canvas.getBoundingClientRect();
      const coversScreen =
        rect.x === 0 &&
        rect.y === 0 &&
        rect.width === screen.width &&
        rect.height === screen.height;
      return [
        Number(
          canvas === document.querySelector("canvas") && (!borderless || coversScreen)
        ),
        canvas.width,
        canvas.height
      ];
    }, borderless);
    await page.evaluate(() => document.exitFullscreen());
    await page.waitForFunction(() => {
      const canvas = document.querySelector("canvas");
      return (
        !document.fullscreenElement && canvas?.width === 192 && canvas.height === 124
      );
    });
    assert.deepEqual(errors, []);
    output = output.replace(pendingLine, `$1 ${state.join(" ")}`);
  }
  process.stdout.write(output);
} finally {
  release();
  await browser?.close();
  await new Promise<void>((resolve, reject) =>
    server.close((error) => (error ? reject(error) : resolve()))
  );
}
