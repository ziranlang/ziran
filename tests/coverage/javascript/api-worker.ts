import path from "node:path";
import { pathToFileURL } from "node:url";
import { buildSync } from "esbuild";

// The API programs start after Test262, hours after the freeze. Bundle their
// worker so it runs the measured source rather than a later checkout edit.
export function freezeApiWorker(root: string, directory: string) {
  const entry = path.join(root, "tests/coverage/typescript/programs.ts");
  const outfile = path.join(directory, "javascript-programs.cjs");
  buildSync({
    entryPoints: [entry],
    // Module paths resolve inside the frozen directory, never the checkout. They
    // differ from the worker's own path, which command line modules look for.
    define: {
      "import.meta.url": JSON.stringify(
        pathToFileURL(path.join(directory, "frozen-module.ts")).href
      ),
      "import.meta.dirname": JSON.stringify(directory)
    },
    // The freezer's own bundler comes along unused, with a harmless warning.
    logOverride: { "require-resolve-not-external": "silent" },
    bundle: true,
    platform: "node",
    target: "node22",
    format: "cjs",
    outfile
  });
  return outfile;
}
