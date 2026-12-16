import { chromium } from "playwright-core";
import { transform } from "esbuild";
import { readFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
import assert from "node:assert/strict";

const current = readFileSync("src/platform/web/frames.ts", "utf8");
const baseline = execFileSync("git", ["show", "HEAD:src/platform/web/frames.ts"], {
  encoding: "utf8"
});
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  args: ["--no-sandbox"]
});
try {
  const results = [];
  for (const source of [baseline, current]) {
    const page = await browser.newPage();
    const js = await transform(source, {
      loader: "ts",
      format: "iife",
      globalName: "frames"
    });
    await page.addScriptTag({ content: js.code });
    results.push(
      await page.evaluate(async () => {
        const element = document.createElement("div");
        element.style.cssText = "width:100px;height:100px";
        document.body.append(element);
        let probes = 0,
          calls = 0;
        const original = element.getClientRects.bind(element);
        element.getClientRects = () => {
          probes++;
          return original();
        };
        const controller = new AbortController();
        const host = frames.frameHost(() => {}, controller.signal);
        const bindings = [
          {
            element,
            handler: () => {
              calls++;
              return false;
            }
          }
        ];
        host.update(bindings);
        for (let i = 0; i < 72; i++) {
          host.update(bindings);
        }
        const queuedProbes = probes;
        element.style.display = "none";
        await new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
        controller.abort();
        element.remove();
        return { queuedProbes, hiddenCalls: calls };
      })
    );
    await page.close();
  }
  assert.equal(results[0].queuedProbes, 73);
  assert.equal(results[1].queuedProbes, 1);
  assert.equal(results[1].hiddenCalls, 0);
  console.log(
    JSON.stringify({
      baseline: results[0],
      current: results[1],
      reduction: "98.6% visibility probes during queued pointer refreshes"
    })
  );
} finally {
  await browser.close();
}
