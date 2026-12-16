// Execute the same compiled Markdown bodies on native, portable and browser hosts.
import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { buildSync } from "esbuild";
import { createHash } from "node:crypto";
import { chromium } from "playwright-core";
import { readerSetup } from "../../../src/zx/reader.ts";
import { freezeWorker } from "../freeze.ts";
import { nativeCompiler } from "../native.ts";

const [image, output, compiler] = process.argv.slice(2);
const root = process.cwd(),
  directory = path.dirname(image);

function run(command: string, args: string[]) {
  return execFileSync(command, args, {
    cwd: root,
    encoding: "utf8",
    timeout: 600000,
    maxBuffer: 32 * 1024 * 1024
  });
}

const worker = path.join(directory, "markdown-portable.mjs");
freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
const portable = run(process.execPath, [worker, image]);
const nativeDir = path.join(directory, path.basename(image) + "-native");
fs.mkdirSync(nativeDir, { recursive: true });
const binary = nativeCompiler(root, nativeDir, run, compiler)(image);
const native = run(binary, []);
const bundle = buildSync({
  stdin: {
    resolveDir: root,
    contents:
      readerSetup() +
      `
import {decode} from './src/zx/format.ts';
import {Runtime} from './src/platform/web/runtime.ts';
globalThis.markdownRun=async(bytes)=>{let output='';
 await new Runtime(decode(new Uint8Array(bytes)),{write:(text,kind)=>{output+=text+(kind==='line'?'\\n':'');}}).start();
 return output;};`
  },
  loader: { ".wasm": "binary" },
  bundle: true,
  platform: "browser",
  format: "iife",
  write: false
});
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true
});
try {
  const page = await browser.newPage();
  await page.addScriptTag({ content: bundle.outputFiles[0].text });
  const observed = await page.evaluate(
    async (bytes) => (globalThis as any).markdownRun(bytes),
    [...fs.readFileSync(image)]
  );
  const digest = (data: Buffer | string) =>
    createHash("sha256").update(data).digest("hex");
  const artifacts = {
    image: digest(fs.readFileSync(image)),
    portable_worker: digest(fs.readFileSync(worker)),
    native_binary: digest(fs.readFileSync(binary)),
    browser_bundle: digest(bundle.outputFiles[0].text)
  };
  fs.writeFileSync(
    output,
    JSON.stringify({
      portable,
      native,
      browser: observed,
      browserVersion: browser.version(),
      artifacts
    })
  );
} finally {
  await browser.close();
}
