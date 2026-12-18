// Check that each page's live preview actually renders in headless Chromium.
//   node scripts/ui_preview_check.mjs <base-url> <page.html>...
// Prints "READY <page>" or "DEAD <page>" per page; a framework earns its
// /ui card only when its page reports READY. Chromium comes from $CHROME.
import { chromium } from 'playwright-core';

const [base, ...pages] = process.argv.slice(2);
if (!base || !pages.length) {
  console.error('usage: node scripts/ui_preview_check.mjs <base-url> <page.html>...');
  process.exit(2);
}
const executablePath = process.env.CHROME || '/usr/bin/chromium';
const browser = await chromium.launch({ executablePath });
for (const path of pages) {
  const page = await browser.newPage();
  try {
    await page.goto(`${base}/${path}`, { waitUntil: 'networkidle', timeout: 30000 });
    await page.waitForSelector('.preview iframe.ready', { timeout: 15000 });
    console.log(`READY ${path}`);
  } catch {
    console.log(`DEAD ${path}`);
  } finally {
    await page.close();
  }
}
await browser.close();
