// Run each image in a separate process so unsupported loops cannot stall a suite.
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { createRequire } from "node:module";
import { webBindings } from "../../src/platform/web/execution.ts";

import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

declare const __ZIRAN_PAGE_RUNTIME__: string | undefined;

const bytes = fs.readFileSync(process.argv[2]);
const image = decode(bytes);
if (
  typeof __ZIRAN_PAGE_RUNTIME__ === "string" &&
  webBindings(image).natives.has("html.document")
) {
  const { chromium } = createRequire(path.resolve("package.json"))("playwright-core");
  // Keep the Linux singleton socket below the Unix path limit, even
  // when a managed test directory has a long absolute path.
  const env = { ...process.env };
  if (process.platform === "linux" && Buffer.byteLength(os.tmpdir()) > 55) {
    process.chdir(os.tmpdir());
    env.TMPDIR = `/proc/${process.pid}/cwd`;
  }
  const browser = await chromium.launch({
    env,
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    headless: true
  });
  try {
    const page = await browser.newPage();
    await page.addScriptTag({ type: "module", content: __ZIRAN_PAGE_RUNTIME__ });
    await page.waitForFunction(
      () => typeof (globalThis as any).runImage === "function"
    );
    process.stdout.write(
      await page.evaluate(
        (input: number[]) => (globalThis as any).runImage(input),
        Array.from(bytes)
      )
    );
  } finally {
    await browser.close();
  }
} else {
  await new Runtime(image, {
    write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
  }).start();
}
