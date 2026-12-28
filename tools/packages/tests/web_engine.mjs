// Names the packages whose images need the Wasm C executor on the web even in a program
// that uses the page. Such a page has no DOM. Run by all_images.py with the image files.
import fs from "node:fs";
import path from "node:path";
import { decode } from "../../../src/zx/format.ts";
import { useCExecutor, webBindings } from "../../../src/platform/web/execution.ts";

const names = new Set();
for (const file of process.argv.slice(2)) {
  const program = decode(new Uint8Array(fs.readFileSync(file)));
  const bindings = webBindings(program);
  bindings.natives.add("html.document");
  if (useCExecutor(bindings)) {
    names.add(path.basename(file).split("__")[0]);
  }
}
console.log(JSON.stringify([...names].sort()));
