import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { isDeepStrictEqual } from "node:util";
import { compilerBuild } from "../compiler.ts";

type Input = { path: string; sha256: string };
const hash = (data: Buffer | string) => createHash("sha256").update(data).digest("hex");

function digest(file: string) {
  const hash = createHash("sha256");
  const buffer = Buffer.allocUnsafe(1024 * 1024);
  const fd = fs.openSync(file, "r");
  try {
    for (;;) {
      const size = fs.readSync(fd, buffer);
      if (!size) {
        return hash.digest("hex");
      }
      hash.update(buffer.subarray(0, size));
    }
  } finally {
    fs.closeSync(fd);
  }
}

// Pin the executables before compiling the images. Compilation still reads
// imported modules and C headers, so verify their hashes again after the batch.
export function luaMeasurement(
  directory: string,
  oracle: string,
  run: (command: string, args: string[]) => string
) {
  function capture() {
    const file = path.join(directory, "inputs.json");
    run("python3", ["scripts/site_coverage.py", "capture", "lua", "--output", file]);
    return JSON.parse(fs.readFileSync(file, "utf8")) as {
      commit: string;
      inputs: Input[];
    };
  }
  const before = capture();
  const compiler = path.join(directory, "ziran-compile");
  const runner = path.join(directory, "ziran-run");
  const provider = path.join(directory, "zx-modules.so");
  run("sh", [
    "tools/native-env",
    "make",
    "-s",
    "-j1",
    `BUILD_DIR=${compilerBuild}`,
    path.join(compilerBuild, "ziran-compile"),
    path.join(compilerBuild, "ziran-run"),
    path.join(compilerBuild, "zx-modules.so")
  ]);
  for (const file of [compiler, runner, provider]) {
    fs.copyFileSync(path.join(compilerBuild, path.basename(file)), file);
  }
  const files: Record<string, string> = {
    compiler,
    runner,
    "zx-modules.so": provider,
    reference: oracle
  };
  const fingerprint = () =>
    Object.fromEntries(Object.entries(files).map(([key, file]) => [key, digest(file)]));
  const artifacts = fingerprint();
  function verify(frozen: boolean) {
    const live = (item: Input) =>
      !frozen ||
      item.path.startsWith("modules/") ||
      item.path.startsWith("tests/coverage/lua/") ||
      item.path.startsWith("src/compiler/frontends/c99/include/");
    const inputs = (rows: Input[]) => rows.filter(live).map((i) => [i.path, i.sha256]);
    const current = inputs(capture().inputs);
    if (!isDeepStrictEqual(current, inputs(before.inputs))) {
      const now = new Map(current.map(([key, value]) => [key, value]));
      const changed = inputs(before.inputs).filter(
        ([key, value]) => now.get(key) !== value
      );
      throw Error(
        `Lua inputs changed during measurement: ${changed.map(([key]) => key).join(", ") || "new inputs"}`
      );
    }
    if (!isDeepStrictEqual(artifacts, fingerprint())) {
      throw Error("Lua execution artifacts changed");
    }
  }
  function add(name: string, file: string) {
    files[name] = file;
    artifacts[name] = digest(file);
  }
  return {
    compiler,
    runner,
    ready() {
      add("native_host", path.join(directory, "native-host.o"));
      add("native_runtime", path.join(directory, "native-runtime.o"));
      add("web_module", path.join(directory, "web-bootstrap-web-native-module.mjs"));
      add("web_wasm", path.join(directory, "web-bootstrap-web.wasm"));
      add("web_bridge", path.join(directory, "web-bridge.mjs"));
      verify(false);
    },
    linked(binary: string) {
      add("native", binary);
    },
    finish(outputs: string[][]) {
      verify(true);
      return {
        capture: before,
        capture_sha256: hash(JSON.stringify(before)),
        artifacts: { ...artifacts, expected: hash(JSON.stringify(outputs)) },
        validated_before_and_after_freeze: true,
        artifacts_stable: true,
        imports_stable: true
      };
    }
  };
}
