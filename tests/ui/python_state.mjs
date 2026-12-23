// Opens web builds one after another, takes the same steps in each and prints the
// pictures' digests and what the page said: node python_state.mjs STEPS FOLDER…
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [steps, ...folders] = process.argv.slice(2);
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
  for (const folder of folders) {
    const page = await browser.newPage({ viewport: { width: 420, height: 300 } });
    const said = [],
      pictures = [];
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
    for (const step of JSON.parse(steps)) {
      if (typeof step === "string") {
        await page.mouse.click(70, 48);
        await page.keyboard.type(step, { delay: 40 });
        // Without focus the field has no blinking caret.
        await page.mouse.click(410, 290);
      } else if (step >= 0) {
        await page.mouse.click(step, 16);
        await page.mouse.move(410, 290);
      }
      await page.waitForTimeout(300);
      const picture = await page.screenshot();
      pictures.push(createHash("sha256").update(picture).digest("hex"));
    }
    if (process.env.PICTURE) {
      await page.screenshot({ path: process.env.PICTURE });
    }
    console.log(JSON.stringify({ pictures, said }));
    await page.close();
  }
} finally {
  await browser.close();
}
