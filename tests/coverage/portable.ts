// Run each image in a separate process so unsupported loops cannot stall a suite.
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { createRequire } from "node:module";
import { isolateWindow, secureWindow } from "./javascript/isolated-window.ts";
import { usesPage, webBindings } from "../../src/platform/web/execution.ts";

import { nodeNative, nodeValueService } from "../../src/platform/posix/node-host.ts";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

declare const __ZIRAN_PAGE_RUNTIME__: string | undefined;

const bytes = fs.readFileSync(process.argv[2]);
const image = decode(bytes);
const engine =
  process.argv[3] === "--web-engine"
    ? {
        source: fs.readFileSync(process.argv[4], "utf8"),
        binary: new Uint8Array(fs.readFileSync(process.argv[5]))
      }
    : undefined;
if (engine && typeof __ZIRAN_PAGE_RUNTIME__ !== "string") {
  throw Error("The browser runtime was not captured for this engine");
}
if (
  typeof __ZIRAN_PAGE_RUNTIME__ === "string" &&
  (engine || process.argv.includes("--secure-window") || usesPage(webBindings(image)))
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
    if (process.argv.includes("--test262-isolated")) {
      await isolateWindow(page);
    } else if (process.argv.includes("--secure-window")) {
      await secureWindow(page);
    }
    // CanBlock agents need a real dedicated worker, including for the test
    // driver itself. A cross-origin isolated Window still cannot suspend.
    const payload = {
      input: new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength),
      wasm: engine,
      asyncTest: process.argv.includes("--test262-async")
    };
    if (process.argv.includes("--test262-worker")) {
      const result = await page.evaluate(
        async ({
          runtime,
          payload: message
        }: {
          runtime: string;
          payload: typeof payload;
        }) => {
          // Chromium needs the creator's event loop to start a worker. The
          // page owns all agents so a blocking caller never stalls a launch.
          const entry = `let next = 0;
        self.__startTest262Agent = (url) => {
          const id = next++;
          self.postMessage({id, url});
          return { postMessage(value) { self.postMessage({id, value}); } };
        };
        self.onmessage = async ({ data }) => {
          try {
            self.postMessage({ output: await self.runImage(data.input, data.asyncTest, data.wasm) });
          } catch (error) {
            self.postMessage({ error: String(error) + "\\n" + error.stack });
          }
        };`;
          const url = URL.createObjectURL(
            new Blob([runtime, "\n", entry], { type: "text/javascript" })
          );
          const agent = new Worker(url, { type: "module" });
          const children: Worker[] = [];
          try {
            return await new Promise<string>((resolve, reject) => {
              agent.onerror = (event) => reject(Error(event.message));
              agent.onmessage = ({ data }) => {
                if (data.url) {
                  const child = new Worker(data.url);
                  child.onerror = agent.onerror;
                  children[data.id] = child;
                } else if ("id" in data) {
                  children[data.id].postMessage(data.value);
                } else if (data.error) reject(Error(data.error));
                else resolve(data.output);
              };
              agent.postMessage(message);
            });
          } finally {
            for (const child of children) child.terminate();
            agent.terminate();
            URL.revokeObjectURL(url);
          }
        },
        { runtime: __ZIRAN_PAGE_RUNTIME__, payload }
      );
      process.stdout.write(result);
    } else {
      await page.addScriptTag({ type: "module", content: __ZIRAN_PAGE_RUNTIME__ });
      await page.waitForFunction(
        () => typeof (globalThis as any).runImage === "function"
      );
      process.stdout.write(
        await page.evaluate(
          ({ input, asyncTest, wasm }: typeof payload) =>
            (globalThis as any).runImage(input, asyncTest, wasm),
          payload
        )
      );
    }
  } finally {
    await browser.close();
  }
} else {
  await new Runtime(image, {
    collector: globalThis.gc
      ? { collect: globalThis.gc, heapBytes: () => process.memoryUsage().heapUsed }
      : undefined,
    native: nodeNative,
    callValueService: nodeValueService,
    write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
  }).start();
}
