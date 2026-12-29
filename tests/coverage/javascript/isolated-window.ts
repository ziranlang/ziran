import { once } from "node:events";
import { createServer } from "node:http";
import type { Page } from "playwright-core";

// Chromium exposes shared memory only in a cross-origin isolated document.
// Keep ordinary library and document.all cases on their original blank page.
export async function isolateWindow(page: Page) {
  await openLoopback(page, true);
}

// Secure APIs need a trustworthy origin. Do not grant shared memory to an
// ordinary library program or give it access to another program's storage.
export async function secureWindow(page: Page) {
  await openLoopback(page, false);
}

async function openLoopback(page: Page, isolate: boolean) {
  const isolated = createServer((_request, response) => {
    response.writeHead(200, {
      "Content-Type": "text/html",
      ...(isolate
        ? {
            "Cross-Origin-Opener-Policy": "same-origin",
            "Cross-Origin-Embedder-Policy": "require-corp"
          }
        : {})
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
    if (
      !(await page.evaluate(
        (expected) => isSecureContext && crossOriginIsolated === expected,
        isolate
      ))
    ) {
      throw Error("Unexpected page security context");
    }
  } finally {
    isolated.close();
  }
}
