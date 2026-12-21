import { chromium } from "playwright-core";
import { resolve } from "node:path";
import { performance } from "node:perf_hooks";

// Serve just the build artifacts in a fresh, isolated browser context. All
// API requests still go directly to the public Gitea service, without cookies.
const origin = "https://git.waozi.xyz/modules/";
const browser = await chromium.launch({ executablePath: "/usr/bin/chromium" });
try {
  const page = await browser.newPage();
  await page.route(origin + "**", async (route) => {
    const name =
      new URL(route.request().url()).pathname.slice("/modules/".length) || "index.html";
    if (!/^index[.\w-]+$/.test(name)) {
      throw new Error(`Unexpected asset ${name}`);
    }
    await route.fulfill({ path: resolve("../kryon/modules/build", name) });
  });
  const failures = [];
  let responses = 0;
  const pending = new Set();
  let lastResponse = "none";
  let lastResponseAt = 0;
  const progress = new Map();
  page.on("request", (request) => {
    const url = new URL(request.url());
    if (url.pathname.startsWith("/api/")) {
      pending.add(request);
    }
  });
  page.on("requestfinished", (request) => pending.delete(request));
  page.on("console", (message) => {
    if (
      message.type() === "error" &&
      !message.text().startsWith("Failed to load resource:")
    ) {
      failures.push(message.text().slice(0, 240));
    }
  });
  page.on("pageerror", (error) => failures.push(error.message));
  page.on("response", (response) => {
    const url = new URL(response.url());
    if (url.pathname.startsWith("/api/")) {
      responses++;
      lastResponseAt = performance.now();
      const kind = url.pathname.endsWith("/status")
        ? "CI"
        : url.pathname.endsWith("/zx-package.json")
          ? "manifest"
          : url.pathname.includes("/zx-index/")
            ? "registry"
            : url.pathname.endsWith("/repos")
              ? "repositories"
              : "details";
      progress.set(kind, (progress.get(kind) ?? 0) + 1);
      lastResponse = `${url.pathname} HTTP ${response.status()}`;
      // The catalog probes unpublished registry generations and manifests.
      if (!response.ok() && response.status() !== 404) {
        failures.push(`${url.pathname} returned HTTP ${response.status()}`);
      }
    }
  });
  page.on("requestfailed", (request) => {
    pending.delete(request);
    failures.push(`${new URL(request.url()).pathname} ${request.failure()?.errorText}`);
  });
  const start = performance.now();
  await page.goto(origin);
  await page.waitForSelector("#search");
  const ui = Math.round(performance.now() - start);
  // Navigation and detail controls can be disabled independently of refresh.
  // Stop on terminal errors too, even if no modules could be loaded.
  const ready = await page
    .waitForFunction(
      () => {
        const status = document.querySelector(".notice")?.textContent?.trim() ?? "";
        const refresh = document.querySelector("header button");
        return (
          status.startsWith("Live Gitea data") ||
          (refresh &&
            !refresh.disabled &&
            !/^(Connecting|Opening|Reading)/.test(status))
        );
      },
      null,
      { timeout: 300000 }
    )
    .catch((error) => {
      if (error.name !== "TimeoutError") {
        throw error;
      }
      return null;
    });
  const count = await page.locator(".module-link").count();
  const notice = (await page.locator(".notice").innerText()).trim();
  console.log(
    `Modules • UI ${ui} ms • ${count} entries • ${notice} • ${responses} API responses`
  );
  if (!ready || !count || !notice.startsWith("Live Gitea data") || failures.length) {
    const requests = [...pending].map((request) => new URL(request.url()).pathname);
    const idle = lastResponseAt ? Math.round(performance.now() - lastResponseAt) : null;
    throw new Error(
      `Catalog ${ready ? "failed" : "timed out"}. Last response ${lastResponse}. ` +
        `Time since last response (ms) ${idle}. Counts ${JSON.stringify(Object.fromEntries(progress))}. ` +
        `Pending ${requests.join(", ") || "none"}. ${failures.slice(0, 5).join(". ")}`
    );
  }
  const elapsed = [];
  for (let trial = 0; trial < 3; trial++) {
    for (const query of ["text", "UI", "terminal"]) {
      const [duration, matches] = await page.evaluate(async (q) => {
        const input = document.querySelector("#search");
        const begin = performance.now();
        input.value = q;
        input.dispatchEvent(new Event("input", { bubbles: true }));
        await new Promise((done) =>
          requestAnimationFrame(() => requestAnimationFrame(done))
        );
        return [
          Math.round(performance.now() - begin),
          document.querySelectorAll(".module-link").length
        ];
      }, query);
      if (!matches || matches >= count) {
        throw new Error(`Unexpected results for ${query}: ${matches}`);
      }
      elapsed.push(duration);
    }
  }
  console.log(
    `Modules • filter through two animation frames (ms) ${elapsed.join(", ")} • median ${elapsed.slice().sort((a, b) => a - b)[4]}`
  );
} finally {
  await browser.close();
}
