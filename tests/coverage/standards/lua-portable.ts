// Run the real Lua C/Wasm provider through the production web bridge.
import fs from "node:fs";
import { pathToFileURL } from "node:url";
import { decode } from "../../../src/zx/format.ts";
import { Runtime } from "../../../src/platform/web/runtime.ts";
import { prepareNatives } from "../../../src/platform/web/native.ts";

const image = fs.readFileSync(process.argv[2]);
const module = await import(pathToFileURL(process.argv[3]).href);
const runtime = new Runtime(decode(image), {
  write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
});
const natives = await prepareNatives(module.default, () => runtime, image);
runtime.native = natives.native;
try {
  await natives.start();
} finally {
  natives.dispose();
}
