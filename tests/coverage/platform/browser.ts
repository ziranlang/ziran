// Browser backend driver: builds the web target from the same ZX image the
// interpreter and native builds use, serves it over loopback HTTP and runs
// it in headless Chromium until the program prints DONE.

import { spawn } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { chromium } from "playwright-core";

export interface BrowserRun {
  lines: string[];
  error?: string;
}

const root = path.resolve(import.meta.dirname, "../../..");

// Playwright needs a real executable path; resolve the first browser binary
// on PATH so CHROMIUM stays optional.
function chromiumPath(): string {
  if (process.env.CHROMIUM !== undefined) {
    return process.env.CHROMIUM;
  }

  const directories = (process.env.PATH ?? "").split(":");

  for (const name of ["chromium", "chromium-browser", "google-chrome"]) {
    for (const directory of directories) {
      const candidate = path.join(directory, name);

      try {
        fs.accessSync(candidate, fs.constants.X_OK);

        return candidate;
      } catch {
        // Keep scanning the remaining PATH entries.
      }
    }
  }

  return "chromium";
}

const TYPES: Record<string, string> = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm",
  ".zx": "application/octet-stream",
  ".data": "application/octet-stream"
};

function serve(
  directory: string
): Promise<{ close: () => Promise<void>; port: number }> {
  return new Promise((resolve, reject) => {
    const server = http.createServer((request, response) => {
      const name = new URL(request.url ?? "/", "http://127.0.0.1").pathname.slice(1);
      const file = path.join(directory, path.basename(name));

      if (!fs.existsSync(file)) {
        response.writeHead(404);
        response.end();

        return;
      }

      response.setHeader(
        "Content-Type",
        TYPES[path.extname(file)] ?? "application/octet-stream"
      );
      response.setHeader("Access-Control-Allow-Origin", "*");
      fs.createReadStream(file).pipe(response);
    });
    server.once("error", reject);
    server.listen(0, "127.0.0.1", () => {
      const address = server.address();
      const port = typeof address === "object" && address !== null ? address.port : 0;

      resolve({
        port,
        close: () =>
          new Promise((done) => {
            server.close(() => done());
          })
      });
    });
  });
}

export async function runInBrowser(
  buildDirectory: string,
  entry: string,
  scratch: string,
  timeoutMs: number
): Promise<BrowserRun> {
  const fileServer = await serve(buildDirectory);
  const lines: string[] = [];
  let failure: string | undefined;
  const browser = await chromium.launch({
    executablePath: chromiumPath(),
    headless: true,
    args: [
      "--autoplay-policy=no-user-gesture-required",
      "--disable-dev-shm-usage",
      "--no-sandbox"
    ]
  });

  try {
    const page = await browser.newPage();
    page.setDefaultTimeout(timeoutMs);
    page.on("console", (message) => {
      const text = message.text();

      if (text.startsWith("CASE ") || text === "DONE") {
        lines.push(text);
      }
    });
    page.on("pageerror", (error) => {
      failure = failure ?? `page error: ${error.message}`;
    });
    await page.goto(`http://127.0.0.1:${fileServer.port}/${entry}.html`);

    // A trusted pointer event is the documented audio activation workflow;
    // the program retries play until the context opens, and the interpreter
    // cases precede audio so one click here is enough.
    await page.mouse.click(220, 160);

    const deadline = Date.now() + timeoutMs;
    let nextActivation = Date.now() + 400;

    while (!lines.includes("DONE") && Date.now() < deadline && failure === undefined) {
      // Repeated trusted clicks keep granting the audio activation the
      // program retries on, whatever the program's current boot stage.
      if (Date.now() >= nextActivation) {
        await page.mouse.click(220, 160);
        nextActivation = Date.now() + 1500;
      }

      await new Promise((resolve) => setTimeout(resolve, 250));
    }

    if (!lines.includes("DONE") && failure === undefined) {
      failure = `timed out after ${Math.round(timeoutMs / 1000)}s with ${lines.length} lines`;
    }
  } catch (error) {
    failure = failure ?? String(error);
  } finally {
    await browser.close();
    await fileServer.close();
  }

  return { lines, error: failure };
}

export async function buildWeb(image: string, output: string): Promise<void> {
  const build = spawn(
    path.join(root, "ziran"),
    ["build", image, "--target", "web", "-o", output],
    {
      cwd: root,
      stdio: ["ignore", "pipe", "pipe"]
    }
  );
  let diagnostics = "";

  build.stderr.on("data", (chunk: Buffer) => {
    diagnostics += chunk.toString("utf8");
  });

  await new Promise<void>((resolve, reject) => {
    build.once("error", reject);
    build.once("exit", (code) => {
      if (code === 0) {
        resolve();
      } else {
        reject(new Error(`web build failed (${code}): ${diagnostics.trim()}`));
      }
    });
  });
}
