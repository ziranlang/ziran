// Check one host-free Requests image in the actual Chromium portable runtime.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { buildSync } from "esbuild";
import { chromium } from "playwright-core";
import { readerSetup } from "../../../src/zx/reader.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const image = path.resolve(process.argv[2]);
const expected = fs.readFileSync(process.argv[3], "utf8").trimEnd();
// Lua images use the production C/Wasm execution provider, as the standard
// frontend verifier does. Other host-free images use Runtime directly.
const nativePrefix = process.argv[4] && path.resolve(process.argv[4]);
const nativeImports = nativePrefix
  ? `import factory from ${JSON.stringify(nativePrefix + "-native-module.mjs")};
     import wasmBinary from ${JSON.stringify(nativePrefix + ".wasm")};
     import {prepareNatives} from './src/platform/web/native.ts';`
  : "";
const start = nativePrefix
  ? `const natives = await prepareNatives(options => factory({...options,wasmBinary}), () => runtime, bytes);
     runtime.native = natives.native;
     try { await natives.start(); } finally { natives.dispose(); }`
  : "await runtime.start();";
const bundle = buildSync({
  loader: { ".wasm": "binary" },
  target: "es2022",
  stdin: {
    contents:
      readerSetup() +
      `
      import {Runtime} from './src/platform/web/runtime.ts';
      import {decode} from './src/zx/format.ts';
      ${nativeImports}
      window.observations = async () => {
        const bytes = new Uint8Array(await (await fetch('/probe.zx')).arrayBuffer());
        const output = [];
        const runtime = new Runtime(decode(bytes), {
          write:(text,kind)=>output.push(kind === 'line' ? text + '\\n' : text)
        });
        ${start}
        return output.join('');
      };`,
    resolveDir: root
  },
  bundle: true,
  external: ["node:*"],
  format: "esm",
  platform: "browser",
  write: false
}).outputFiles[0];
const browser = await chromium.launch({
  headless: true,
  executablePath:
    process.env.CHROMIUM ??
    execFileSync("which", ["chromium"], { encoding: "utf8" }).trim()
});
try {
  const page = await browser.newPage();
  await page.route("http://127.0.0.1/**", (route) =>
    route.request().url().endsWith("/probe.zx")
      ? route.fulfill({ path: image })
      : route.fulfill({
          contentType: "text/html",
          body: "<!doctype html><title>Requests portable primitives</title>"
        })
  );
  await page.goto("http://127.0.0.1/");
  await page.addScriptTag({ content: bundle.text, type: "module" });
  assert.equal((await page.evaluate(() => window.observations())).trimEnd(), expected);
  console.log("PASS Chromium portable runtime: exact host-free image observations");
} finally {
  await browser.close();
}
