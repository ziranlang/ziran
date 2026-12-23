// Check the site before a deploy. Run from the Ziran root after rebuilding the
// live apps and running live.mjs:
//
//   node site-kryon/design/check.mjs
//
// Each live image must be in the ZX01 format the current SDK reads, and each
// live page must carry the integrity and version of its own build. Headless
// Chromium then opens every page from this folder, with any other network
// request refused. A page fails on an uncaught error, a console error, a
// failed request or horizontal overflow, and a live app also fails if its
// view never replaces the loading status.
import { createHash } from "node:crypto";
import { existsSync, readFileSync, statSync } from "node:fs";
import { createServer } from "node:http";
import { extname, join, sep } from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";
import { isCurrentZxImage } from "../../src/zx/format.ts";

const site = fileURLToPath(new URL("../", import.meta.url));
const apps = ["explorer", "kanban", "workbook", "clock", "terminal"];
const pages = ["/", "/getting-started", "/modules/"];
const failures = [];

function report(name, problems) {
  console.log(`${problems.length ? "FAIL" : "ok  "} ${name}`);
  for (const problem of problems) {
    console.log(`     ${problem}`);
    failures.push(`${name}: ${problem}`);
  }
}

// The same values live.mjs writes into each page.
for (const app of apps) {
  const directory = join(site, "live", app);
  const image = readFileSync(join(directory, "index-web.zx"));
  const code = readFileSync(join(directory, "index.js"));
  const html = readFileSync(join(directory, "index.html"), "utf8");
  const integrity = "sha256-" + createHash("sha256").update(image).digest("base64");
  const version = createHash("sha256").update(code).digest("hex").slice(0, 16);
  const problems = [];
  if (!isCurrentZxImage(image)) {
    problems.push(
      "index-web.zx is not in the current ZX01 format. Rebuild it (README.md)."
    );
  }
  if (
    !html.includes(`integrity="${integrity}"`) ||
    !html.includes(`index.js?v=${version}`)
  ) {
    problems.push(
      "index.html does not match this build. Run node site-kryon/design/live.mjs."
    );
  }
  report(`live/${app} build`, problems);
}

// Mirror the content types and nosniff header of the deployed site.
const types = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".css": "text/css",
  ".wasm": "application/wasm",
  ".json": "application/json",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".webp": "image/webp",
  ".svg": "image/svg+xml",
  ".ico": "image/x-icon",
  ".woff2": "font/woff2",
  ".txt": "text/plain; charset=utf-8",
  ".xml": "application/xml"
};
const server = createServer((request, response) => {
  let file = join(site, decodeURIComponent(new URL(request.url, "http://x").pathname));
  if (existsSync(file) && statSync(file).isDirectory()) {
    file = join(file, "index.html");
  } else if (!existsSync(file) && existsSync(file + ".html")) {
    file += ".html";
  }
  if (
    !file.startsWith(site) ||
    file.includes(`${sep}design${sep}`) ||
    !existsSync(file)
  ) {
    response.writeHead(404).end();
    return;
  }
  response.writeHead(200, {
    "Content-Type": types[extname(file)] ?? "application/octet-stream",
    "X-Content-Type-Options": "nosniff"
  });
  response.end(readFileSync(file));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const origin = `http://127.0.0.1:${server.address().port}`;

const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
  // The live apps render with WebGL 2. Use the software renderer.
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});

async function open(path, width, check) {
  const context = await browser.newContext({ viewport: { width, height: 900 } });
  const problems = [];
  await context.route("**/*", (route) => {
    const url = route.request().url();
    if (url.startsWith(origin) || url.startsWith("data:") || url.startsWith("blob:")) {
      return route.continue();
    }
    problems.push(`requested ${url}`);
    return route.abort();
  });
  const page = await context.newPage();
  page.on("pageerror", (error) => problems.push(`error: ${error.message}`));
  page.on("console", (message) => {
    if (message.type() === "error") {
      problems.push(`console: ${message.text()}`);
    }
  });
  page.on("requestfailed", (request) => {
    if (request.url().startsWith(origin)) {
      problems.push(`failed: ${request.url()} ${request.failure()?.errorText}`);
    }
  });
  page.on("response", (response) => {
    if (response.status() >= 400) {
      problems.push(`${response.status()}: ${response.url()}`);
    }
  });
  try {
    await page.goto(origin + path, { waitUntil: "load" });
    await check(page, problems);
  } catch (error) {
    problems.push(error.message.split("\n")[0]);
  }
  await context.close();
  report(`${path} at ${width}px`, problems);
}

// The page keeps its loading status until the started app mounts its view.
// If the app cannot start, the status says so in place of its progress bar.
// Transparent accessibility elements cover parts of the canvas, so only test
// its presence.
async function started(frame, problems) {
  const result = await frame.waitForFunction(
    () => {
      const status = document.getElementById("kryon-start");
      if (status && !status.querySelector('[role="progressbar"]')) {
        return status.textContent.trim();
      }
      return (
        !status &&
        [...document.querySelectorAll("canvas")].some((canvas) => canvas.width > 0) &&
        "started"
      );
    },
    null,
    { timeout: 60000 }
  );
  const state = await result.jsonValue();
  if (state !== "started") {
    problems.push(state);
  }
}

async function fits(page, problems) {
  const [scroll, width] = await page.evaluate(() => [
    document.documentElement.scrollWidth,
    innerWidth
  ]);
  if (scroll > width) {
    problems.push(`page is ${scroll}px wide in a ${width}px viewport`);
  }
}

try {
  for (const path of pages) {
    for (const width of [320, 390, 1440]) {
      await open(path, width, fits);
    }
  }
  for (const app of apps) {
    for (const width of [390, 1440]) {
      await open(`/live/${app}/`, width, started);
    }
  }
  // The homepage loads each app in a frame when its tab opens.
  await open("/", 1440, async (page, problems) => {
    for (const app of apps) {
      const tab = page.locator(`#tab-${app}`);
      await tab.click();
      const panel = await tab.getAttribute("aria-controls");
      const frame = await (
        await page.locator(`#${panel} iframe`).elementHandle()
      ).contentFrame();
      await frame.waitForURL(`**/live/${app}/`);
      await started(frame, problems);
    }
  });
} finally {
  await browser.close();
  server.close();
}
if (failures.length) {
  console.log(`${failures.length} problem(s)`);
  process.exitCode = 1;
}
