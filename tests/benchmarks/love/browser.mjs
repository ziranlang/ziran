import { chromium } from "playwright-core";

const [, , executablePath, url] = process.argv;
const browser = await chromium.launch({
  executablePath,
  args: [
    "--use-gl=angle",
    "--use-angle=swiftshader",
    "--enable-unsafe-swiftshader",
    "--autoplay-policy=no-user-gesture-required"
  ]
});
try {
  const page = await browser.newPage({ viewport: { width: 800, height: 600 } });
  const output = [];
  page.on("console", (message) => output.push(message.text()));
  const done = page.waitForEvent("console", {
    predicate: (message) => message.text().includes("FINISHED\t"),
    timeout: 600000
  });
  const error = new Promise((_, reject) => {
    page.on("console", (message) => {
      if (/^Error: /m.test(message.text())) {
        reject(Error(message.text().slice(0, 1000)));
      }
    });
    page.on("pageerror", reject);
    page.on("crash", () => reject(Error("Benchmark page crashed")));
  });
  try {
    await Promise.all([page.goto(url), Promise.race([done, error])]);
    if (!(await page.evaluate(() => crossOriginIsolated))) {
      throw Error("Browser timing requires cross-origin isolation");
    }
    console.log(output.join("\n"));
  } catch (e) {
    console.error(output.join("\n").slice(-2000));
    throw e;
  }
} finally {
  await browser.close();
}
