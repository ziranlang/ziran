// Execute the independent checker output in a fresh document per example.
// The only injected module is the same print sink used by the Node oracle.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium } from "playwright-core";
import { secureWindow } from "../javascript/isolated-window.ts";

const directory = process.cwd();
const env = { ...process.env };
if (process.platform === "linux" && Buffer.byteLength(os.tmpdir()) > 55) {
  process.chdir(os.tmpdir());
  env.TMPDIR = `/proc/${process.pid}/cwd`;
}
const browser = await chromium.launch({
  env,
  headless: true,
  executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium"
});
try {
  const blank = await browser.newPage();
  const sink = fs.readFileSync(
    path.join(directory, "node_modules/ziran/index.js"),
    "utf8"
  );
  const results: Record<string, string> = {};
  for (const { id, secureContext } of JSON.parse(
    fs.readFileSync(path.join(directory, "browser.json"), "utf8")
  )) {
    const source = fs.readFileSync(path.join(directory, "oracle", id + ".js"), "utf8");
    const page = secureContext ? await browser.newPage() : blank;
    try {
      if (secureContext) {
        await secureWindow(page);
      }
      results[id] = await page.evaluate(
        async ({ source, sink }) => {
          const frame = document.createElement("iframe");
          document.body.appendChild(frame);
          const program = frame.contentWindow! as Window & {
            coverageLines: string[];
            Function: FunctionConstructor;
          };
          const moduleURL = (text: string) =>
            URL.createObjectURL(new Blob([text], { type: "text/javascript" }));
          const printer = moduleURL(sink);
          const code = moduleURL(source.replace('from "ziran"', `from "${printer}"`));
          try {
            program.coverageLines = [];
            const fixture = await program.Function("url", "return import(url)")(code);
            await fixture.main();
            if (!program.coverageLines.length) {
              throw Error("missing output");
            }
            return program.coverageLines.join("\n");
          } finally {
            URL.revokeObjectURL(code);
            URL.revokeObjectURL(printer);
            frame.remove();
          }
        },
        { source, sink }
      );
    } catch (error) {
      throw Error(`Browser reference failed for ${id}: ${error}`);
    } finally {
      if (secureContext) {
        await page.close();
      }
    }
  }
  console.log(JSON.stringify(results));
} finally {
  await browser.close();
}
