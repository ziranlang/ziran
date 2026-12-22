// Run one image in the browser's runner: output on stdout, and a nonzero
// status after an uncaught error or a trap.
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";
import reader from "../../build/zx-reader.wasm";
import { Runtime } from "../../src/platform/web/runtime.ts";

function report(error: unknown) {
  console.error(error instanceof Error ? `${error.name}: ${error.message}` : error);
  process.exit(1);
}

process.on("uncaughtException", report);
process.on("unhandledRejection", report);
installReader(reader);
const runtime = new Runtime(decode(fs.readFileSync(process.argv[2])), {
  write: (text, kind) => fs.writeSync(1, kind === "line" ? text + "\n" : text)
});
await runtime.start();
