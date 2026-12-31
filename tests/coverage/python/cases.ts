import fs from "node:fs";
import path from "node:path";
import { parentPort, workerData } from "node:worker_threads";
import { decode } from "../../../src/zx/format.ts";
import {
  useCExecutor,
  usesPage,
  webBindings
} from "../../../src/platform/web/execution.ts";
import { webArguments } from "../freeze.ts";
import { nativeLinker } from "../native.ts";
import { commands, failureDetail, verifyPageInputs } from "./commands.ts";

export type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
  requires?: "linux-process";
};
type Program = {
  source: string;
  targets: string[];
  gui: boolean;
  stdin: string;
  receiver: string | null;
};

const {
  root,
  pageRoot,
  environment,
  scratch,
  directory,
  compiler,
  runner,
  worker,
  engine
} = workerData;
fs.mkdirSync(directory);
const run = commands(root, directory, environment);
// Worker executables load the same frozen HTML provider as the interpreter.
fs.symlinkSync(path.join(scratch, "zx-html.so"), path.join(directory, "zx-html.so"));

function linker(html: boolean) {
  return nativeLinker(
    directory,
    run,
    compiler,
    path.join(scratch, "include/src"),
    path.join(scratch, "runtime.o"),
    "python_coverage_register",
    [path.join(scratch, "python-host.o")],
    html
  );
}

const standalone = linker(false);
const withHtml = linker(true);
const image = path.join(directory, "program.zx");
// Build the image as a web page and run it in Chromium. The driver fails when
// the console differs from the expected output.
function runPage(expected: string) {
  const page = path.join(directory, "page");
  fs.rmSync(page, { recursive: true, force: true });
  fs.mkdirSync(page);
  const output = path.join(page, "index");
  // The page builder needs the whole SDK, not only the frozen imports.
  run("env", [
    `ZIRAN_ROOT=${pageRoot}`,
    `XDG_CACHE_HOME=${scratch}/page-cache`,
    compiler,
    "build",
    image,
    "--target",
    "web",
    "-o",
    output
  ]);
  if (!fs.existsSync(`${output}.wasm`)) {
    throw Error("The web build did not select the Wasm C executor");
  }
  fs.copyFileSync(`${output}.html`, path.join(page, "client.html"));
  const [stdout, stderr] = JSON.parse(expected) as [string, string];
  fs.writeFileSync(path.join(directory, "page.txt"), stdout);
  const diagnostics = path.join(directory, "page.stderr");
  fs.writeFileSync(diagnostics, stderr);
  const driver = path.join(pageRoot, "tests/zx-image/web_browser.mjs");
  run(process.execPath, [driver, directory, "page", "--stderr", diagnostics]);
  return expected;
}

for (const {
  source,
  targets,
  gui,
  stdin,
  receiver
} of workerData.programs as Program[]) {
  const executeProgram = (command: string, args: string[]) =>
    gui
      ? run(path.join(root, "tools/private-display"), [command, ...args], stdin)
      : run(command, args, stdin);
  const expected = executeProgram("python3", ["-I", source]);
  if (!expected) {
    throw Error(`No reference output for ${source}`);
  }
  let childProcess = false;
  if (receiver) {
    // Attribute only calls executed by the reference. The normal run remains
    // the oracle, and every backend must reproduce its entire output.
    const observed = path.join(directory, `${path.basename(source)}.calls.json`);
    const monitored = executeProgram("python3", [
      "-I",
      path.join(scratch, "observe.py"),
      source,
      receiver,
      observed
    ]);
    if (monitored !== expected) {
      throw Error(`Call monitoring changed reference output for ${source}`);
    }
    const calls: string[] = JSON.parse(fs.readFileSync(observed, "utf8"));
    targets.push(...calls);
    // Require both operations in the monitored CPython run. Merely importing
    // os, validating arguments or using a watcher does not require a child.
    childProcess =
      calls.includes("stdlib.os.waitpid") &&
      calls.some((name) => /^stdlib\.os\.(posix_spawnp?|spawn[lv]p?e?)$/.test(name));
  }
  const results: Result[] = [];
  const backends: Record<string, string> = {};
  const errors: string[] = [];
  const stages = function* (): Generator<[string, () => string]> {
    yield ["compile", () => run(compiler, ["source", source, "-o", image])];
    yield ["zx", () => executeProgram(runner, [image])];
    if (!gui && !childProcess) {
      // Use the engine that a web build picks for this image. The suite cannot
      // feed standard input to a page, so those programs run in Node.
      const program = decode(fs.readFileSync(image));
      if (!stdin && useCExecutor(webBindings(program))) {
        // Keep provenance errors outside the per-backend failure handler. A
        // mixed build invalidates the measurement, not the Python example.
        verifyPageInputs(pageRoot, workerData.pageInputs);
        yield ["browser", () => runPage(expected)];
        verifyPageInputs(pageRoot, workerData.pageInputs);
      } else {
        yield [
          "portable",
          () => executeProgram(process.execPath, webArguments(image, [worker], engine))
        ];
      }
    }
    const bindings = webBindings(decode(fs.readFileSync(image)));
    const native = usesPage(bindings) ? withHtml : standalone;
    yield ["native", () => executeProgram(native(image), [])];
  };
  for (const [name, execute] of stages()) {
    try {
      const output = execute();
      if (name !== "compile" && output !== expected) {
        throw Error(
          `Expected ${JSON.stringify(expected)}, got ${JSON.stringify(output)}`
        );
      }
      backends[name] = "pass";
    } catch (error) {
      if (error instanceof Error && "code" in error) {
        throw error;
      }
      backends[name] = "fail";
      errors.push(`${name} ${failureDetail(error, directory, scratch, root)}`);
      if (name === "compile") {
        break;
      }
    }
  }
  for (const feature of targets) {
    results.push({
      id: `${path.basename(source)}-${feature}`,
      feature,
      status: errors.length ? "fail" : "pass",
      backends,
      ...(childProcess ? { requires: "linux-process" as const } : {}),
      ...(errors.length ? { detail: errors.join("\n") } : {})
    });
  }
  parentPort!.postMessage({ expected, results });
}
