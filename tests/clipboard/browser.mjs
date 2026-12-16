// Run with the compiled tests/clipboard/paste.ts image in a private browser.
import assert from "node:assert/strict";
import { buildSync } from "esbuild";
import { chromium } from "playwright-core";
import { readerSetup } from "../../src/zx/reader.ts";

const bundle = buildSync({
  stdin: {
    resolveDir: process.cwd(),
    contents:
      readerSetup() +
      `
      import { Runtime, serviceHost } from './src/platform/web/runtime.ts';
      import { decode } from './src/zx/format.ts';
      import { prepare } from './modules/clipboard/timed-web.ts';
      const program = decode(await (await fetch('/paste.zx')).arrayBuffer());
      const runtime = new Runtime(program, {
        callValueService: (name, request) => name === 'clipboard' ? service.callValue(request) : undefined
      });
      const host = serviceHost(program, () => runtime, (m, i) => runtime.exportAt(m,i));
      const service = prepare(host);
      await runtime.prepare();
      window.clip = {host, service, start:host.portable('startPaste'), poll:host.portable('pollPaste'),
        text:host.portable('startText'), pollText:host.portable('pollText')};`
  },
  loader: { ".wasm": "binary" },
  external: ["node:*"],
  bundle: true,
  format: "esm",
  write: false
}).outputFiles[0];
const browser = await chromium.launch({
  headless: true,
  executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium"
});
try {
  const page = await browser.newPage({
    permissions: ["clipboard-read", "clipboard-write"]
  });
  page.on("pageerror", (error) => console.error(error));
  await page.route("http://127.0.0.1/**", (route) => {
    const path = new URL(route.request().url()).pathname;
    if (path === "/paste.zx") {
      return route.fulfill({ path: process.argv[2] });
    }
    if (path === "/qr.png") {
      return route.fulfill({ path: "examples/module-libraries/fixtures/qr.png" });
    }
    return route.fulfill({
      contentType: "text/html",
      body: "<!doctype html><title>Clipboard probe</title>"
    });
  });
  await page.goto("http://127.0.0.1/");
  await page.addScriptTag({ type: "module", content: bundle.text });
  await page.waitForFunction(() => window.clip, null, { timeout: 5000 });
  const result = await page.evaluate(async () => {
    const { host, start, poll, text, pollText } = window.clip;
    async function complete(result, next) {
      for (let i = 0; i < 500 && result === null; i++) {
        await new Promise((resolve) => setTimeout(resolve, 10));
        result = next();
      }
      if (result === null) {
        throw Error("Clipboard timeout");
      }
      return result;
    }
    const png = await (await fetch("/qr.png")).blob();
    await navigator.clipboard.write([
      new ClipboardItem({
        "image/png": png,
        "text/plain": new Blob(["caption"], { type: "text/plain" })
      })
    ]);
    // Browsers can re-encode on write. Compare the bytes offered by read().
    const expected = await (await navigator.clipboard.read())[0].getType("image/png");
    const pending = start();
    const busy = start();
    const blocked = text("busy");
    const image = await complete(pending, poll);
    if (image.kind !== "image") {
      throw Error(JSON.stringify(image));
    }
    const file = host.takeDroppedFile(image.path);
    const hash = async (blob) =>
      Array.from(
        new Uint8Array(await crypto.subtle.digest("SHA-256", await blob.arrayBuffer()))
      ).join(",");
    const same =
      file instanceof File &&
      file.type === "image/png" &&
      file.name.endsWith(".png") &&
      (await hash(file)) === (await hash(expected));
    const consumed =
      host.takeDroppedFile(image.path) === undefined && poll().error === "empty";
    const value = "café\nline two";
    const copied = await complete(text(value), pollText);
    const plain = await complete(start(), poll);
    const original = await complete(text(null), pollText);
    await navigator.clipboard.writeText("");
    const empty = await complete(start(), poll);
    return {
      pending,
      busy: busy.error,
      blocked,
      same,
      consumed,
      copied,
      plain,
      original,
      empty: empty.error
    };
  });
  const text = "café\nline two";
  assert.deepEqual(result, {
    pending: null,
    busy: "unavailable",
    blocked: false,
    same: true,
    consumed: true,
    copied: true,
    plain: { ok: true, kind: "text", text },
    original: text,
    empty: "empty"
  });
  const cdp = await page.context().newCDPSession(page);
  await cdp.send("Browser.setPermission", {
    permission: { name: "clipboard-read" },
    setting: "denied",
    browserContextId: (await cdp.send("Target.getTargetInfo")).targetInfo
      .browserContextId,
    origin: "http://127.0.0.1"
  });
  assert.equal(
    await page.evaluate(async () => {
      let result = window.clip.start();
      for (let i = 0; i < 500 && result === null; i++) {
        await new Promise((resolve) => setTimeout(resolve, 10));
        result = window.clip.poll();
      }
      return result?.error;
    }),
    "denied"
  );
  console.log(
    "Chromium PNG File SHA-256, single redemption, pending, busy, copy, paste empty and denial passed"
  );
} finally {
  await browser.close();
}
