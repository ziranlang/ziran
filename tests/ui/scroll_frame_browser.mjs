import { chromium } from "playwright-core";
import { transform } from "esbuild";
import { readFileSync } from "node:fs";
import assert from "node:assert/strict";

const js = await transform(readFileSync("src/platform/web/frames.ts", "utf8"), {
  loader: "ts",
  format: "iife",
  globalName: "frames"
});
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  args: ["--no-sandbox"]
});
try {
  const page = await browser.newPage();
  await page.addScriptTag({ content: js.code });
  const result = await page.evaluate(async () => {
    const element = document.createElement("div");
    element.style.cssText = "height:100px;overflow-y:auto";
    element.innerHTML = '<div style="height:600px">Selectable scroll content</div>';
    document.body.append(element);
    let refreshes = 0,
      desired = 40;
    const controller = new AbortController();
    const host = frames.frameHost(() => refreshes++, controller.signal);
    host.update([{ element, handler: () => ({ scrollY: desired }) }]);
    const tick = () =>
      new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
    await tick();
    const first = element.scrollTop;
    desired = 99999;
    await tick();
    const maximum = element.scrollTop;
    desired = -10;
    await tick();
    const minimum = element.scrollTop;
    controller.abort();
    return { first, maximum, minimum, refreshes };
  });
  assert.deepEqual(result, { first: 40, maximum: 500, minimum: 0, refreshes: 0 });
  console.log(
    "Browser frame scroll: absolute pixels, native bounds, zero view refreshes passed"
  );
} finally {
  await browser.close();
}
