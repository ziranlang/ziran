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
    const a = document.createElement("div"),
      b = document.createElement("div");
    a.style.height = b.style.height = "100px";
    document.body.append(a, b);
    let paints = 0,
      refreshes = 0,
      global = false;
    const controller = new AbortController();
    const scene = () => paints++;
    const host = frames.frameHost(() => refreshes++, controller.signal);
    host.update([
      { element: a, handler: () => ({ scene: true }), scene },
      { element: b, handler: () => (global ? true : { scene: true }), scene }
    ]);
    const tick = () => new Promise((r) => requestAnimationFrame(r));
    await tick();
    const first = { paints, refreshes };
    global = true;
    await tick();
    controller.abort();
    return { first, paints, refreshes };
  });
  assert.deepEqual(result, {
    first: { paints: 1, refreshes: 0 },
    paints: 1,
    refreshes: 1
  });
  console.log(
    "Browser Three frames: scene update once, no view rebuild; true still rebuilds"
  );
} finally {
  await browser.close();
}
