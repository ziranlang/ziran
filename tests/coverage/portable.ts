// Run each image in a separate process so unsupported loops cannot stall a suite.
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

await new Runtime(decode(fs.readFileSync(process.argv[2])), {
  write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
}).start();
