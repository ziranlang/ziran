import { readFile } from "node:fs/promises";
import { runBrowser } from "./web_browser.mjs";
import { verifyMath } from "./js_math_compare.mjs";

const reference = process.argv[4]
  ? JSON.parse(await readFile(process.argv[4], "utf8"))
  : undefined;
await runBrowser(
  process.argv[2],
  process.argv[3],
  reference
    ? {
        complete: (text) => text.trimEnd().endsWith("]"),
        check: (text) => verifyMath("Chromium", JSON.parse(text), reference)
      }
    : undefined
);
