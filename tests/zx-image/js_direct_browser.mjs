import { runBrowser } from "./web_browser.mjs";

// The page prints one line for a pass and names each result which differs.
const finished = (text) => /PASS|FAILED/.test(text);
await runBrowser(process.argv[2], process.argv[3], {
  complete: finished,
  check(text) {
    if (!text.includes("results equal PASS")) {
      throw Error(text);
    }
    return text.trim();
  }
});
