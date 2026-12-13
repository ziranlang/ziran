import path from "node:path";
import { parentPort, workerData } from "node:worker_threads";
import { nativeLinker } from "../native.ts";
import { runtimeAdapter } from "../conformance/adapter.ts";
import { commands } from "./commands.ts";

const {
  root,
  scratch,
  directory,
  compiler,
  runner,
  worker,
  test262Node,
  builtins,
  includeDirectory,
  harness,
  cases
} = workerData;
const { command, requireCommand } = commands(root, process.env);
const build = nativeLinker(
  directory,
  requireCommand,
  compiler,
  includeDirectory,
  path.join(scratch, "runtime.o")
);
const compare = runtimeAdapter({
  scratch: directory,
  compiler,
  runner,
  worker,
  test262Node,
  builtins,
  corpus: { harness },
  build,
  command,
  requireCommand,
  detail: (error: unknown) =>
    (error instanceof Error ? error.message : String(error))
      .replaceAll(directory, "<case>")
      .replaceAll(scratch, "<case>")
      .replaceAll(root + "/", "")
      .trim()
      .slice(0, 320)
});
for (const item of cases) {
  parentPort!.postMessage(compare(item, true));
}
