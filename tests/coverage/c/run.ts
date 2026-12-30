import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { freeze } from "../freeze.ts";
import { cases } from "./cases.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  detail?: string;
  backends: Record<string, string>;
};

export function c() {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-c99-coverage-"));
  const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0", ZIRAN_ROOT: root };
  for (const name of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[name];
  }
  const stdin = path.join(directory, "stdin.txt");
  fs.writeFileSync(stdin, "17\n");
  function command(executable: string, args: string[], cwd = directory) {
    // Open a fresh file for each process. Children that do not read stdin
    // can exit before a pipe write completes.
    const fd = fs.openSync(stdin, "r");
    try {
      const result = spawnSync(executable, args, {
        cwd,
        stdio: [fd, "pipe", "pipe"],
        env,
        encoding: "utf8",
        timeout:
          executable === "make" || (executable === "sh" && args[1] === "make")
            ? 600000
            : 60000,
        maxBuffer: 4 * 1024 * 1024
      });
      if (result.error) {
        throw result.error;
      }
      return {
        ok: result.status === 0,
        signal: result.signal,
        stdout: result.stdout,
        stderr: result.stderr || result.signal || ""
      };
    } finally {
      fs.closeSync(fd);
    }
  }
  try {
    function run(executable: string, args: string[]) {
      const result = command(executable, args, root);
      if (!result.ok) {
        throw Error(result.stderr || `Command failed: ${executable}`);
      }
      return result.stdout;
    }
    const {
      compiler: imageCompiler,
      runner,
      worker,
      native: build,
      finish
    } = freeze("c", root, directory, run);
    function compileImage(source: string) {
      const image = source + ".zx";
      run(imageCompiler, ["source", source, "-o", image]);
      return fs.readFileSync(image);
    }
    // Fixtures rely on assert: each backend must reach main and propagate failure.
    const canarySource = path.join(directory, "assert-canary.c");
    fs.writeFileSync(
      canarySource,
      "#include <assert.h>\nint main(void) { assert(0); return 0; }\n"
    );
    const canaryBytes = compileImage(canarySource);
    const canaryImage = path.join(directory, "assert-canary.zx");
    fs.writeFileSync(canaryImage, canaryBytes);
    if (command(runner, [canaryImage]).ok) {
      throw Error("C ZX backend ignored the assertion canary");
    }
    const portableScript = worker;
    const portableCanary = command(process.execPath, [portableScript, canaryImage]);
    if (portableCanary.ok || !portableCanary.stderr.includes("assertion failed")) {
      throw Error(
        "Portable ZX backend did not propagate the assertion canary: " +
          portableCanary.stderr
      );
    }
    const canaryNative = build(canaryImage);
    if (command(canaryNative, []).ok) {
      throw Error("Native ZX backend ignored the assertion canary");
    }
    const compiler = process.env.CC || "cc";
    const results: Result[] = [];
    const reference: string[][] = [];
    for (const test of cases) {
      const source = path.join(directory, test.id + ".c");
      fs.writeFileSync(source, test.source);
      const oracle = path.join(directory, test.id + "-oracle");
      let referenceSource = source;
      if (test.oracleSource) {
        referenceSource = path.join(directory, test.id + "-oracle.c");
        fs.writeFileSync(referenceSource, test.oracleSource);
      }
      const checked = command(compiler, [
        "-std=c99",
        "-pedantic-errors",
        "-O0",
        referenceSource,
        "-lm",
        "-o",
        oracle
      ]);
      if (test.diagnostic) {
        reference.push([test.id, checked.stderr]);
        if (checked.ok || !test.diagnostic.test(checked.stderr)) {
          throw Error(`Missing C99 oracle diagnostic ${test.id}: ${checked.stderr}`);
        }
        let detail = "Expected compiler diagnostic, but compilation succeeded";
        let status: Result["status"] = "fail";
        try {
          compileImage(source);
        } catch (error) {
          detail = String(error)
            .replaceAll(directory + "/", "")
            .trim();
          if (test.diagnostic.test(detail)) {
            status = "pass";
          }
        }
        results.push({
          id: test.id,
          feature: test.feature,
          status,
          backends: { compile: status },
          detail: status === "fail" ? detail : undefined
        });
        continue;
      }
      if (!checked.ok) {
        throw Error(`Invalid C99 oracle fixture ${test.id}: ${checked.stderr}`);
      }
      const expected = command(oracle, []);
      reference.push([test.id, expected.stdout, expected.signal ?? "success"]);
      function matches(actual: ReturnType<typeof command>) {
        return (
          (test.abort ? actual.signal === "SIGABRT" : actual.ok) &&
          actual.stdout === expected.stdout
        );
      }
      if (!matches(expected)) {
        throw Error(`Invalid C99 expectation ${test.id}: ${expected.stderr}`);
      }
      const result: Result = {
        id: test.id,
        feature: test.feature,
        status: "fail",
        backends: {}
      };
      let bytes: Buffer;
      try {
        bytes = compileImage(source);
        if (test.typedComplex) {
          // The portable decoder lowers typed instructions to its execution
          // view. Inspect the wire graph to distinguish typed arithmetic from
          // dynamic BINARY operations.
          const image = source + ".zx";
          fs.writeFileSync(image, bytes);
          const inspected = command(imageCompiler, ["inspect", image, "--graph"]);
          if (!inspected.ok) {
            throw Error(inspected.stderr);
          }
          const graph = JSON.parse(inspected.stdout).graph as {
            functions: {
              blocks: {
                instructions: { intrinsic?: string; operands: number[] }[];
              }[];
            }[];
          };
          const operations = graph.functions.flatMap((fn) =>
            fn.blocks.flatMap((block) => block.instructions)
          );
          if (
            operations.some(
              (op) =>
                (op.intrinsic === "BUILTIN" && op.operands[1] === 72) ||
                (op.intrinsic === "BINARY" &&
                  op.operands[1] >= 0 &&
                  op.operands[1] <= 3)
            )
          ) {
            throw Error(
              "C complex lowering still depends on boxed FROUND or dynamic arithmetic"
            );
          }
        }
      } catch (error) {
        result.backends.compile = "fail";
        result.detail = String(error)
          .replaceAll(directory + "/", "")
          .trim();
        results.push(result);
        continue;
      }
      const image = path.join(directory, test.id + ".zx");
      fs.writeFileSync(image, bytes);
      const details: string[] = [];
      const interpreted = command(runner, [image]);
      result.backends.zx = matches(interpreted) ? "pass" : "fail";
      if (result.backends.zx === "fail") {
        details.push(`zx: ${interpreted.stderr || "output mismatch"}`);
      }
      try {
        const observed = command(process.execPath, [portableScript, image]);
        result.backends.portable = matches(observed) ? "pass" : "fail";
        if (result.backends.portable === "fail") {
          details.push(`portable: ${observed.stderr || "output mismatch"}`);
        }
      } catch (error) {
        result.backends.portable = "fail";
        details.push(`portable: ${error}`);
      }
      try {
        const executable = build(image);
        const native = command(executable, []);
        result.backends.native = matches(native) ? "pass" : "fail";
        if (result.backends.native === "fail") {
          details.push(`native: ${native.stderr || "output mismatch"}`);
        }
      } catch (error) {
        result.backends.native = "fail";
        details.push(`native: ${error}`);
      }
      result.status = details.length ? "fail" : "pass";
      if (details.length) {
        result.detail = details.join("; ").replaceAll(directory + "/", "");
      }
      results.push(result);
    }
    // Report the same observed outcome for each explicitly exercised API in a
    // clause program, including any backend failure or compile diagnostic.
    for (const [index, test] of cases.entries()) {
      for (const feature of test.apis ?? []) {
        results.push({ ...results[index], id: feature.replaceAll("/", "-"), feature });
      }
    }
    return Object.assign(results, { measurement: finish(reference) });
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
}
