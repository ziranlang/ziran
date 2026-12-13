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
    await route.fulfill({ path: resolve("apps/kryon/modules/build", name) });
  });
  const start = performance.now();
  await page.goto(origin);
  await page.waitForSelector("#search");
  const ui = Math.round(performance.now() - start);
  await page.waitForFunction(
    () =>
      document.querySelectorAll(".module-link").length > 0 &&
      !document.querySelector("button[disabled]") &&
      !document.querySelector(".notice").textContent.includes("Reading public"),
    null,
    { timeout: 120000 }
  );
  const count = await page.locator(".module-link").count();
  const notice = await page.locator(".notice").innerText();
  console.log(`Modules • UI ${ui} ms • ${count} entries • ${notice}`);
  if (!notice.includes("Live Gitea data")) {
    throw new Error("Catalog did not load in full");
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
