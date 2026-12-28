// Test262 requires a real Window for document.all and non-blocking agents.
import { isolateWindow } from "./isolated-window.ts";
import fs from "node:fs";
import os from "node:os";
import { chromium } from "playwright-core";
import {
  checkDocumentAll,
  checkWindowAgent,
  scriptBody,
  scriptHarness,
  type ScriptCase
} from "../conformance/scripts.ts";

const {
  cases,
  harness
}: {
  cases: (ScriptCase & { id: string })[];
  harness: Record<string, string>;
} = JSON.parse(fs.readFileSync(0, "utf8"));
const env = { ...process.env };
if (process.platform === "linux" && Buffer.byteLength(os.tmpdir()) > 55) {
  process.chdir(os.tmpdir());
  env.TMPDIR = `/proc/${process.pid}/cwd`;
}
const browser = await chromium.launch({
  env,
  headless: true,
  executablePath: env.CHROMIUM ?? "/usr/bin/chromium"
});
const results: Record<string, { count: number } | { error: string }> = {};
try {
  for (const item of cases) {
    if (
      Boolean(item.htmlDDA) === (item.canBlock === false) ||
      !item.includes ||
      item.module ||
      item.dependencies ||
      item.throws ||
      item.raw
    ) {
      throw Error(`Expected a Window Script: ${item.id}`);
    }
    const helpers = scriptHarness(harness, item.includes);
    const page = await browser.newPage();
    try {
      if (item.canBlock === false) {
        await isolateWindow(page);
      }
      const count = await page.evaluate(
        async ({ body, async }) => {
          const execute = new Function(
            "finish",
            `
          const $262 = { IsHTMLDDA: document.all };
          function $DONE(error) { finish(error, __checks); }
          ${body}
          return __checks;`
          );
          if (!async) {
            return execute();
          }
          return new Promise<number>((resolve, reject) => {
            let done = false;
            const timer = setTimeout(() => reject(Error("Missing $DONE()")), 5000);
            execute((error: unknown, checks: number) => {
              clearTimeout(timer);
              if (done || error) {
                reject(Error(done ? "Repeated $DONE()" : String(error)));
              }
              done = true;
              // Include the remaining promise jobs in the completion check.
              setTimeout(() => resolve(checks), 0);
            });
          });
        },
        {
          body: `${item.htmlDDA ? checkDocumentAll : checkWindowAgent}${helpers}\n${scriptBody(item)}`,
          async: !!item.async
        }
      );
      if (!Number.isSafeInteger(count) || count < 0) {
        throw Error("Invalid assertion count");
      }
      results[item.id] = { count };
    } catch (error) {
      results[item.id] = { error: String(error).slice(0, 320) };
    } finally {
      await page.close();
    }
  }
} finally {
  await browser.close();
}
console.log(JSON.stringify(results));
