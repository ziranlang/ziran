// Check that each page's live preview actually renders in headless Chromium.
//   node scripts/ui_preview_check.mjs <base-url> <page.html>...
// Print one result per page. An incomplete gallery must fail the site build.
// Chromium comes from $CHROME.
import { chromium } from "playwright-core";

const [base, ...pages] = process.argv.slice(2);
if (!base || !pages.length) {
  console.error("usage: node scripts/ui_preview_check.mjs <base-url> <page.html>...");
  process.exit(2);
}
const executablePath = process.env.CHROME || "/usr/bin/chromium";
const browser = await chromium.launch({ executablePath });

// A loaded module can still leave a blank canvas or a broken terminal. Check
// each real binding, including C and JS, which do not import a Lua source file.
async function checkLanguages(page, path) {
  const love = path === "examples/love.html";
  if (!love && path !== "examples/xterm.html") {
    return;
  }
  for (const language of ["tsx", "js", "c", "lua"]) {
    await page.locator(`#tab-${language}`).evaluate((tab) => tab.click());
    const frame = page.frameLocator(".preview iframe.ready");
    const canvas = frame.locator("canvas").first();
    await canvas.waitFor({ state: "visible" });
    if (love) {
      const first = await canvas.screenshot();
      let moving = false;
      for (let i = 0; i < 5 && !moving; i++) {
        await canvas.evaluate(() => new Promise(requestAnimationFrame));
        moving = !first.equals(await canvas.screenshot());
      }
      if (!moving) {
        throw new Error(`${language} orbit preview did not advance`);
      }
    } else {
      // Text and controls are mirrored for accessibility. The visible view
      // is the canvas, so exercise the button and check the terminal output.
      await frame
        .getByText("Terminal lab", { exact: true })
        .first()
        .waitFor({ state: "attached" });
      await frame
        .getByText("Colors", { exact: true })
        .first()
        .evaluate((button) => button.click());
      await frame
        .getByText("Red", { exact: true })
        .first()
        .waitFor({ state: "attached" });
    }
  }
}

async function checkPage(path) {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  page.on("console", (message) => {
    if (message.type() === "error") {
      errors.push(message.text());
    }
  });
  try {
    // A busy build server draws 3D pages without a graphics card, many times slower.
    page.setDefaultTimeout(60000);
    await page.goto(`${base}/${path}`, { waitUntil: "networkidle" });
    await page.waitForSelector(".preview iframe.ready");
    await checkLanguages(page, path);
    console.log(`READY ${path}`);
  } catch (error) {
    console.error(`${path} ${errors[0] || error.message}`);
    console.log(`DEAD ${path}`);
  } finally {
    await page.close();
  }
}
// Keep at most two isolated preview contexts alive on the shared runner.
async function checkNextPages() {
  while (pages.length) {
    await checkPage(pages.shift());
  }
}

try {
  await Promise.all([checkNextPages(), checkNextPages()]);
} finally {
  await browser.close();
}
