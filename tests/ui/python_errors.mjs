// Opens a web build, clicks one place and prints what the page then said:
// node python_errors.mjs FOLDER X
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [folder, x] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});
try {
  const page = await browser.newPage({ viewport: { width: 420, height: 100 } });
  const said = [];
  page.on("console", (message) => said.push(message.text()));
  page.on("pageerror", (error) => said.push(error.message));
  await page.route("**/*", (route) => {
    const file = path.join(folder, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  await page.goto("http://127.0.0.1/index.html");
  await page.waitForSelector("canvas");
  await page.waitForTimeout(1500);
  await page.mouse.click(Number(x), 15);
  await page.waitForTimeout(1000);
  console.log(JSON.stringify(said));
} finally {
  await browser.close();
}
