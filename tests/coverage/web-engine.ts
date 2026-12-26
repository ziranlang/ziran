// Run an image on the C engine in Wasm, through the bridge every web build uses.
// Each program has its own process, which ends when no timer is left.
import fs from "node:fs";
import { pathToFileURL } from "node:url";
import { decode } from "../../src/zx/format.ts";
import { prepareNatives } from "../../src/platform/web/native.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

const image = fs.readFileSync(process.argv[2]);
const module = await import(pathToFileURL(process.argv[3]).href);
const input = Buffer.alloc(1);
const runtime = new Runtime(decode(image), {
  readInput: () => (fs.readSync(0, input) ? input[0] : -1),
  write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
});
const natives = await prepareNatives(module.default, () => runtime, image);
runtime.native = natives.native;
await natives.start();
// Only a completed synchronous Test262 script uses the reference host’s
// rejection policy. Startup exceptions still reject the awaited call above.
if (process.argv[4] === "--test262-sync") {
  process.on("unhandledRejection", () => {});
}
