// Render the site's typography, dragon and inline SVG at social-card size.
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
});
try {
  const page = await browser.newPage({ viewport: { width: 1200, height: 630 } });
  for (const [id, file] of Object.entries({
    home: "preview.jpg",
    build: "assets/build-preview.jpg",
    explorer: "live/explorer/preview.jpg",
    kanban: "live/kanban/preview.jpg",
    clock: "live/clock/preview.jpg",
    terminal: "live/terminal/preview.jpg",
    modules: "modules/preview.jpg"
  })) {
    await page.goto(new URL(`preview.html#${id}`, import.meta.url).href);
    await page.locator(`#${id}`).waitFor();
    await page.evaluate(async () => {
      await document.querySelector(":target img").decode();
      await document.fonts.ready;
    });
    await page.screenshot({
      path: fileURLToPath(new URL(`../${file}`, import.meta.url)),
      quality: 92
    });
  }
} finally {
  await browser.close();
}
