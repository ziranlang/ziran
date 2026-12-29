import path from "node:path";
import fs from "node:fs";
import { installReader } from "../../../src/zx/reader.ts";
import { parentPort, workerData } from "node:worker_threads";
import { nativeLinker } from "../native.ts";
import { runtimeAdapter } from "../conformance/adapter.ts";
import { resolutionCase } from "./resolve.ts";
import { parseCase } from "./syntax.ts";
import { commands } from "./commands.ts";

const {
  root,
  scratch,
  directory,
  compiler,
  runner,
  worker,
  libraryWorker,
  engine,
  references,
  includeDirectory,
  prepareServices,
  harness,
  cases
} = workerData;
installReader(new Uint8Array(fs.readFileSync(workerData.reader)));
const { command, requireCommand } = commands(root, process.env, workerData.sourceRoot);
const build = nativeLinker(
  directory,
  requireCommand,
  compiler,
  includeDirectory,
  path.join(scratch, "runtime.o"),
  prepareServices
);
fs.symlinkSync(path.join(scratch, "zx-html.so"), path.join(directory, "zx-html.so"));
const page = {
  worker: libraryWorker,
  build: nativeLinker(
    directory,
    requireCommand,
    compiler,
    includeDirectory,
    path.join(scratch, "runtime.o"),
    prepareServices,
    [],
    true
  )
};
const detail = (error: unknown) =>
  (error instanceof Error ? error.message : String(error))
    .replaceAll(directory, "<case>")
    .replaceAll(scratch, "<case>")
    .replaceAll(root + "/", "")
    .trim()
    .slice(0, 320);
const compare = runtimeAdapter({
  scratch: directory,
  compiler,
  runner,
  worker,
  page,
  engine,
  references,
  corpus: { harness },
  build,
  command,
  requireCommand,
  detail
});
for (const item of cases) {
  parentPort!.postMessage(
    item.resolution
      ? resolutionCase(item, workerData, { command, requireCommand }, detail)
      : item.parse
        ? parseCase(item, workerData, { command, requireCommand }, detail)
        : compare(item, true)
  );
}
