// Shared function-body Test262 adapter. Upstream sources stay in the cache.
import fs from "node:fs";
import path from "node:path";
import { buildSync } from "esbuild";
import type { SpawnSyncReturns } from "node:child_process";
import { webArguments } from "../freeze.ts";
import { decode } from "../../../src/zx/format.ts";
import { webBindings } from "../../../src/platform/web/execution.ts";

import {
  scriptHarness,
  scriptBody,
  scriptProgram,
  type ScriptCase
} from "./scripts.ts";

type Fixture = ScriptCase & { id: string };
export type Result = {
  id: string;
  status: "pass" | "fail" | "unresolved";
  detail?: string;
  source?: string;
  reference?: string;
  backends?: Record<string, string>;
  expected?: string;
  assertions?: Record<string, number>;
};
type RequireCommand = (
  executable: string,
  args: string[],
  input?: string,
  timeout?: number
) => string;
// Pinned engines that establish the expected assertion count of a Test262
// file, with the bundles two of them load.
export type References = {
  node: string;
  jsc: string;
  builtins: string;
  engine262: string;
};
type Adapter = {
  scratch: string;
  compiler: string;
  runner: string;
  worker: string;
  page?: { worker: string; build: (image: string) => string };
  engine: { worker: string; module: string; whole: string[] };
  references: References;
  corpus: { harness: Record<string, string> };
  build: (image: string) => string;
  command: (
    executable: string,
    args: string[],
    input?: string,
    timeout?: number
  ) => SpawnSyncReturns<Buffer>;
  requireCommand: RequireCommand;
  detail: (error: unknown) => string;
};

function referenceVersions() {
  return JSON.parse(
    fs.readFileSync(path.join(import.meta.dirname, "sources.json"), "utf8")
  ).test262;
}

export function referenceEngine(name: "node" | "bun", requireCommand: RequireCommand) {
  const version = referenceVersions()[name];
  const reported = name === "node" ? "process.versions.node" : "Bun.version";
  const [executable, actual] = JSON.parse(
    requireCommand(
      "npm",
      [
        "exec",
        "--yes",
        "--prefer-offline",
        `--package=${name}@${version}`,
        "--",
        name,
        "-p",
        `JSON.stringify([process.execPath, ${reported}])`
      ],
      undefined,
      300000
    )
  );
  if (actual !== version) {
    throw Error(`Unexpected reference engine: ${name} ${actual}, pinned ${version}`);
  }
  return executable as string;
}

// Keep the Test262 engines independent of the Node installation used to run
// the compiler tools, generated programs and portable Ziran interpreter. Node
// supplies V8 and Bun supplies JavaScriptCore. The bundles are written to the
// given paths so a measurement can freeze them.
export function prepareReference(
  root: string,
  bundles: { builtins: string; engine262: string },
  requireCommand: RequireCommand
): References {
  const pin = referenceVersions();
  function installed(name: string, version: string) {
    const actual = JSON.parse(
      fs.readFileSync(path.join(root, "node_modules", name, "package.json"), "utf8")
    ).version;
    if (actual !== version) {
      throw Error(
        `Unexpected Test262 dependency: ${name} ${actual}, pinned ${version}`
      );
    }
  }
  installed("core-js", pin.coreJs);
  installed("@engine262/engine262", pin.engine262);
  buildSync({
    entryPoints: [path.join(root, "tests/coverage/conformance/reference.cjs")],
    bundle: true,
    format: "iife",
    outfile: bundles.builtins
  });
  buildSync({
    entryPoints: [path.join(root, "tests/coverage/conformance/engine262.ts")],
    bundle: true,
    format: "esm",
    platform: "node",
    outfile: bundles.engine262
  });
  return {
    node: referenceEngine("node", requireCommand),
    jsc: referenceEngine("bun", requireCommand),
    ...bundles
  };
}

export function runtimeAdapter({
  scratch,
  compiler,
  runner,
  worker,
  page,
  engine,
  references,
  corpus,
  build,
  command,
  requireCommand,
  detail
}: Adapter) {
  const image = path.join(scratch, "case.zx");
  function compare(item: Fixture, upstream = false): Result {
    if (!item.dependencies) {
      return runCase(item, upstream);
    }
    // Keep relative module names and self imports intact, with no files left
    // over for the next case that intentionally imports a missing module.
    const folder = fs.mkdtempSync(path.join(scratch, "graph-"));
    try {
      const local = (name: string) => {
        if (
          !name.startsWith("test/") ||
          path.normalize(name) !== name ||
          !name.endsWith(".js")
        ) {
          throw Error(`Invalid Test262 module path ${name}`);
        }
        const file = path.join(folder, name);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        return file;
      };
      for (const [name, text] of Object.entries(item.dependencies)) {
        fs.writeFileSync(local(name), text);
      }
      return runCase(item, upstream, local(item.id));
    } finally {
      fs.rmSync(folder, { recursive: true, force: true });
    }
  }
  function runCase(item: Fixture, upstream: boolean, entry?: string): Result {
    const { id, source, includes } = item;
    const helpers = includes && scriptHarness(corpus.harness, includes);
    // Use the Script grammar for Test262 function bodies so ordinary
    // functions can still use await as an identifier.
    const file = entry ?? path.join(scratch, upstream ? "case.js" : "case.mjs");
    let expected: string | undefined;
    let reference: string | undefined;
    const referenceErrors: string[] = [];
    // Choose the polyfill bundle by the upstream feature declaration before
    // execution.
    const useCoreJs =
      upstream &&
      /^features:\s*\[[^\]]*\b(?:iterator-chunking|iterator-includes|Math\.sumPrecise)\b/m.test(
        source.split("---*/", 1)[0]
      );
    const node = [
      "--max-old-space-size=192",
      ...(entry ? ["--experimental-vm-modules"] : []),
      worker,
      "reference",
      ...(useCoreJs ? [references.builtins] : [])
    ];
    // V8 judges every file first. Where it lacks a proposal or fails the
    // file's own assertions, JavaScriptCore and then engine262 establish the
    // expected count. Results carry the name of any engine other than plain V8.
    const engines: [string | undefined, string, string[], number][] = upstream
      ? [
          [useCoreJs ? "core-js" : undefined, references.node, node, 5000],
          ["jsc", references.jsc, [worker, "reference"], 5000],
          [
            "engine262",
            references.node,
            ["--max-old-space-size=512", references.engine262],
            20000
          ]
        ]
      : [[undefined, process.execPath, node, 5000]];
    // Send only helpers requested by this file. Async completion needs a
    // process event loop, which engine262's synchronous worker cannot verify.
    if (entry) {
      engines.splice(1);
    } else if (item.async) {
      engines.splice(2);
    }
    const input = JSON.stringify(
      helpers
        ? {
            source: scriptBody(item),
            helpers,
            async: item.async,
            id,
            module: item.module,
            dependencies: item.dependencies
          }
        : {
            source,
            harness: upstream
              ? {
                  "harness/sta.js": corpus.harness["harness/sta.js"],
                  "harness/assert.js": corpus.harness["harness/assert.js"]
                }
              : undefined
          }
    );
    for (const [name, executable, args, timeout] of engines) {
      try {
        expected = requireCommand(executable, args, input, timeout).replace(/\n$/, "");
        if (
          upstream &&
          (!/^(?:0|[1-9]\d*)$/.test(expected) || !Number.isSafeInteger(+expected))
        ) {
          expected = undefined;
          throw Error("Reference did not report a completed assertion count");
        }
        reference = name;
        break;
      } catch (error) {
        if (!upstream) {
          throw error;
        }
        referenceErrors.push(detail(error));
      }
    }
    // Still execute the unmodified test on every Ziran backend. A file no
    // engine completes never receives differential credit, even if all
    // assertions run.
    const referenceError =
      expected === undefined ? referenceErrors.join("\n") : undefined;
    const fixture = upstream
      ? { id, ...(reference ? { reference } : {}) }
      : { id, source };
    // A reference to createRealm retains the entire isolated global library.
    // Strict SameValue tests exclude eval. Keep the host for identifier escapes
    // as well as direct uses of $262, including aliases and computed members.
    const host =
      source.includes("$262") || source.includes("\\u")
        ? "const $262 = {evalScript: eval, createRealm() {return {global: createRealm()};}};"
        : "";
    const body = includes
      ? scriptProgram(item, scriptHarness(corpus.harness, includes, "ziran"))
      : upstream
        ? `"use strict";
      ${host}
      let __checks = 0;
      const assert = {sameValue(a, b, message) {
        if (!Object.is(a,b)) throw new Error('SameValue mismatch');
        __checks++;
      }};
      ${source}\nprint(__checks);`
        : source;
    fs.writeFileSync(
      file,
      `import { print, createRealm } from "ziran";\n` +
        (item.module ? body : `export function main() {\n${body}\n}\n`)
    );
    // Test262 workers compile and execute concurrently. Count queueing and
    // disk stalls in a bounded wall-clock budget, with no retries or lost errors.
    const caseTimeout = upstream ? 30000 : undefined;
    let documentHost: Adapter["page"];
    try {
      const result = command(compiler, ["source", file], undefined, caseTimeout);
      if (result.status !== 0) {
        throw Error(result.stderr.toString() || "Compilation failed");
      }
      // Script-level `this` can require a Window without explicitly naming
      // document. Reject an invalid image as a compiler failure for this case.
      if (page && webBindings(decode(result.stdout)).natives.has("html.document")) {
        documentHost = page;
      }
      fs.writeFileSync(image, result.stdout);
    } catch (error) {
      return {
        ...fixture,
        expected,
        backends: { compiler: "fail" },
        ...(referenceError === undefined
          ? { status: "fail" as const }
          : { status: "unresolved" as const, assertions: {} }),
        detail: [referenceError, detail(error)].filter(Boolean).join("\n")
      };
    }
    const backends: Record<string, string> = {};
    const assertions: Record<string, number> = {};
    const errors: string[] = [];
    function check(name: string, run: () => string) {
      try {
        const observed = run().replace(/\n$/, "");
        if (upstream) {
          if (!/^(?:0|[1-9]\d*)$/.test(observed) || !Number.isSafeInteger(+observed)) {
            throw Error(`Invalid assertion count ${JSON.stringify(observed)}`);
          }
          assertions[name] = +observed;
        }
        if (expected !== undefined && observed !== expected) {
          throw Error(`Observed ${JSON.stringify(observed)}`);
        }
        backends[name] = expected === undefined ? "unresolved" : "pass";
      } catch (error) {
        backends[name] = "fail";
        errors.push(`${name} ${detail(error)}`);
      }
    }
    // As in the reference, a Test262 file is judged by its completion: it printed its
    // count. An error of a promise that nothing handles ends the program afterwards.
    function complete(executable: string, args: string[]) {
      const result = command(executable, args, undefined, caseTimeout ?? 4000);
      const output = result.stdout.toString();
      if (
        result.status === 0 ||
        (upstream && !item.async && result.status === 1 && /^\d+\n$/.test(output))
      ) {
        return output;
      }
      throw Error(result.stderr.toString() || output || `exited ${result.status}`);
    }
    check("zx", () => complete(runner, [image]));
    check("portable", () =>
      requireCommand(
        process.execPath,
        [
          "--max-old-space-size=192",
          ...webArguments(
            image,
            documentHost ? [documentHost.worker] : [worker, "portable"],
            engine
          ),
          ...(upstream && !item.async ? ["--test262-sync"] : [])
        ],
        undefined,
        caseTimeout ?? 10000
      )
    );
    try {
      const executable = documentHost ? documentHost.build(image) : build(image);
      check("native", () => complete(executable, []));
    } catch (error) {
      backends.nativeBuild = "fail";
      errors.push(`native build ${detail(error)}`);
    }
    if (referenceError !== undefined) {
      return {
        ...fixture,
        status: "unresolved",
        backends,
        assertions,
        detail: [referenceError, ...errors].join("\n")
      };
    }
    return {
      ...fixture,
      expected,
      ...(upstream ? { assertions } : {}),
      backends,
      status: errors.length ? "fail" : "pass",
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  }
  const control = compare(
    {
      id: "adapter-control",
      source:
        "assert.sameValue(NaN, NaN); assert.sameValue(-0, -0); assert.sameValue(6 * 7, 42); Promise.reject(1);"
    },
    true
  );
  if (control.status !== "pass" || control.expected !== "3") {
    throw Error(
      `Runtime adapter failed its control program. ${control.detail ?? control.status}`
    );
  }
  return compare;
}
