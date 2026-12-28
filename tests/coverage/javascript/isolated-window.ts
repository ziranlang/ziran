import { once } from "node:events";
import { createServer } from "node:http";
import type { Page } from "playwright-core";

// Chromium exposes shared memory only in a cross-origin isolated document.
// Keep ordinary library and document.all cases on their original blank page.
export async function isolateWindow(page: Page) {
  const isolated = createServer((_request, response) => {
    response.writeHead(200, {
      "Content-Type": "text/html",
      "Cross-Origin-Opener-Policy": "same-origin",
      "Cross-Origin-Embedder-Policy": "require-corp"
    });
    response.end("<!doctype html><title>Test262</title>");
  });
  try {
    isolated.listen(0, "127.0.0.1");
    await once(isolated, "listening");
    const address = isolated.address();
    if (!address || typeof address === "string") {
      throw Error("Missing isolated origin");
    }
    await page.goto(`http://127.0.0.1:${address.port}/`);
    if (!(await page.evaluate(() => crossOriginIsolated))) {
      throw Error("Window is not isolated");
    }
  } finally {
    isolated.close();
  }
}
