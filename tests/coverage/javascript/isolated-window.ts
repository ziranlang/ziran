import { once } from "node:events";
import { createServer, type IncomingMessage, type ServerResponse } from "node:http";
import type { CDPSession, Page } from "playwright-core";

// Chromium exposes shared memory only in a cross-origin isolated document.
// Keep ordinary library and document.all cases on their original blank page.
export async function isolateWindow(page: Page) {
  await openLoopback(page, true);
}

// Secure APIs need a trustworthy origin. Do not grant shared memory to an
// ordinary library program or give it access to another program's storage.
export async function secureWindow(page: Page) {
  await openLoopback(page, false);
  // Only an explicit request from this private page can trigger browser input or
  // device permission. Neither action is exposed on the listening HTTP server.
  const origin = new URL(page.url()).origin;
  let viewport: CDPSession | undefined;
  for (const action of [
    "keydown",
    "midi",
    "audio-capabilities",
    "touch-portrait",
    "touch-landscape",
    "touch-done"
  ]) {
    await page.route(`${origin}/probe/${action}`, async (route) => {
      const request = route.request();
      if (
        request.method() !== "POST" ||
        request.headers().origin !== origin ||
        request.frame() !== page.mainFrame()
      ) {
        await route.fulfill({ status: 403 });
        return;
      }
      try {
        if (action === "keydown") {
          await page.keyboard.press("a");
        } else if (action === "touch-done") {
          await viewport!.detach();
          viewport = undefined;
        } else if (action === "touch-portrait" || action === "touch-landscape") {
          // The session and viewport live only as long as this private page.
          const landscape = action === "touch-landscape";
          if (!viewport) {
            viewport = await page.context().newCDPSession(page);
            await viewport.send("Emulation.setTouchEmulationEnabled", {
              enabled: true,
              maxTouchPoints: 3
            });
          }
          await viewport.send("Emulation.setDeviceMetricsOverride", {
            mobile: true,
            width: landscape ? 720 : 360,
            height: landscape ? 360 : 720,
            deviceScaleFactor: 1,
            screenOrientation: landscape
              ? { type: "landscapePrimary", angle: 90 }
              : { type: "portraitPrimary", angle: 0 }
          });
        } else if (action === "audio-capabilities") {
          await page.context().grantPermissions(["microphone"], { origin });
        } else {
          // Chromium checks both grants even when the caller disables SysEx.
          await page.context().grantPermissions(["midi", "midi-sysex"], { origin });
        }
        await route.fulfill({ status: 204 });
      } catch (error) {
        await route.fulfill({ status: 500, body: String(error) });
      }
    });
  }
}

// What the private origin of a page answers.
function respond(request: IncomingMessage, response: ServerResponse, isolate: boolean) {
  // Service workers require a same-origin HTTP script, including on update.
  if (
    !isolate &&
    (request.url === "/probe/worker.js" || request.url === "/probe/next.js")
  ) {
    response.writeHead(200, {
      "Content-Type": "text/javascript",
      "Cache-Control": "no-store"
    });
    response.end(`self.addEventListener('message', event => {
        const port = event.ports[0];
        if (event.data === 'roundtrip') {
          port.postMessage(event.data);
          return;
        }
        event.waitUntil(self.clients.matchAll(event.data).then(clients => {
          port.postMessage(clients.some(client => client.id === event.source.id));
        }));
      });`);
    return;
  }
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
}

// Device programs use a separate private origin. This route only acknowledges
// the grant passed to the child process by the host. HTTP cannot grant access.
export async function serveWindow(
  input: (line: string, last: boolean) => boolean,
  device?: "midi" | "audio-capabilities"
) {
  const server = createServer((request, response) => {
    if (request.method === "POST" && request.url!.startsWith("/probe/")) {
      if (device && request.url === `/probe/${device}`) {
        response.writeHead(204).end();
      } else if (
        (request.url === "/probe/keydown" && input("key a\n", true)) ||
        (request.url === "/probe/touch-portrait" &&
          input("touchscreen 360 720 0 3\n", false)) ||
        (request.url === "/probe/touch-landscape" &&
          input("touchscreen 720 360 90 3\n", false)) ||
        (request.url === "/probe/touch-done" && input("", true))
      ) {
        response.writeHead(204).end();
      } else {
        response.writeHead(501).end("The native host cannot do this");
      }
      return;
    }
    respond(request, response, false);
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const address = server.address();
  if (!address || typeof address === "string") {
    throw Error("Missing private origin");
  }
  return `http://127.0.0.1:${address.port}/`;
}

async function openLoopback(page: Page, isolate: boolean) {
  const isolated = createServer((request, response) => {
    respond(request, response, isolate);
  });
  let closeWithPage = false;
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
    if (!isolate) {
      page.once("close", () => {
        isolated.close();
        isolated.closeAllConnections();
      });
      closeWithPage = true;
    }
  } finally {
    if (!closeWithPage) {
      isolated.close();
    }
  }
}
