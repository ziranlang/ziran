// From the SDK root, run tools/private-app node tests/coverage/html/selection.mjs
import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { chromium } from "playwright-core";

const path = "tests/coverage/html/selection.js";
const program = readFileSync(path, "utf8")
  .replace(
    'import { print } from "ziran";',
    "const print = value => output.push(String(value));"
  )
  .replace("export function main", "function main");
const browser = await chromium.launch({ executablePath: "/usr/bin/chromium" });
try {
  const page = await browser.newPage();
  const expected = await page.evaluate(
    `(async () => { const output=[]; ${program}\nconst changed = new Promise(resolve => document.addEventListener('selectionchange', resolve, {once:true}));
      main();
      await changed;
      await new Promise(requestAnimationFrame);
      return output; })()`
  );
  const actual = execFileSync("build/ziran-compile", ["run", path], {
    encoding: "utf8"
  })
    .trimEnd()
    .split("\n");
  assert.deepEqual(actual, expected);
  console.log(`Selection and Range matched Chromium on ${expected.length} probes`);
} finally {
  await browser.close();
}
