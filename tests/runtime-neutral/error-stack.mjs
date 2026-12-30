// Run the same modules/javascript/tests/error-stack.js image with the host
// descriptor and with the image-provided parent on both execution paths.
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { compileSource } from "../../src/platform/web/compile.ts";

const image = fs.readFileSync(process.argv[2]);
for (const compiled of [false, true]) {
  for (const shared of [false, true]) {
    const program = decode(image);
    const runtime = new Runtime(program);
    if (shared) {
      delete runtime.errorPrototype.stack;
    }
    if (compiled) {
      runtime.installCompiled((0, eval)(`(${compileSource(program)})`));
    }
    await runtime.start();
  }
}
