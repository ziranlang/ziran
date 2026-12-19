import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

const library = decode(fs.readFileSync(process.argv[2]));
const runtime = new Runtime(library);
// The interpreter consumer uses start(), as tests/coverage/portable.ts does.
// Browser compilation is a separate host capability.
await runtime.start();
const name = library.strings[library.modules[library.root].id];
assert.equal(runtime.export(name, "probe")(), 43);
await new Runtime(decode(fs.readFileSync(process.argv[3]))).start();
console.log("PASS portable TypeScript consumer: same TS/C99 saved images");
