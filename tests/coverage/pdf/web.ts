// Execute the packaged ZX image with the same string-service dispatch as tools/web/build.ts.
import fs from "node:fs";
import { pathToFileURL } from "node:url";
import { decode } from "../../../src/zx/format.ts";
import { prepareNatives } from "../../../src/platform/web/native.ts";
import { Runtime } from "../../../src/platform/web/runtime.ts";

const image = fs.readFileSync(process.argv[2]);
const module = await import(pathToFileURL(process.argv[3]).href);
let natives: Awaited<ReturnType<typeof prepareNatives>>;
const runtime = new Runtime(decode(image), {
  callService: (name, request) => natives.service(name, request),
  write: (text, kind) => process.stdout.write(kind === "line" ? text + "\n" : text)
});
natives = await prepareNatives(module.default, () => runtime, image);
runtime.native = natives.native;
runtime.nativeResource = natives.resource;
await natives.start();
