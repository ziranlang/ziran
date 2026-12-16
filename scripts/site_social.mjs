// Run `node scripts/site_social.mjs` when the homepage logo or wordmark changes.
import { writeFile } from "node:fs/promises";
import { chromium } from "playwright-core";

const home = new URL("../site/index.html", import.meta.url);
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
});
try {
  const page = await browser.newPage({
    viewport: { width: 1200, height: 630 },
    javaScriptEnabled: false,
    offline: true
  });
  page.setDefaultTimeout(5000);
  await page.goto(home.href);
  // Keep the real header typography and logo together inside a centered square.
  await page.evaluate(() => {
    const header = document.querySelector(".site-header");
    header.replaceChildren(header.querySelector(".site-brand"));
    document.body.replaceChildren(header);
    const style = document.createElement("style");
    style.textContent = `
      .site-header {
        height: 100vh;
        display: grid;
        place-items: center;
        border: none;
        background:
          radial-gradient(ellipse at 50% 55%, #fffdf3 3%, transparent 65%),
          radial-gradient(ellipse at 5% 95%, #b8e7d7, transparent 67%),
          radial-gradient(ellipse at 100% 0%, #c2e7fa, transparent 65%),
          var(--site-bg);
      }
      .site-brand {
        flex-direction: column;
        font-size: 166px;
        gap: 0;
        transform: translateY(-10px);
      }
      .site-brand img { width: 442px; height: auto; }
      .site-brand span { padding: 0; margin-top: -33px; }
    `;
    document.head.append(style);
  });
  await page.evaluate(async () => {
    await document.querySelector(".site-brand img").decode();
    const faces = await document.fonts.load("650 166px Newsreader", "Ziran");
    if (!faces.some((face) => face.family === "Newsreader")) {
      throw new Error("The Ziran wordmark font did not load");
    }
  });
  const png = await page.screenshot({ type: "png" });
  if (png.length >= 1_000_000) {
    throw new Error("Social card exceeds 1 MB");
  }
  await writeFile(new URL("assets/ziran-social.png", home), png);
} finally {
  await browser.close();
}
