// Shared function-body Test262 adapter. Upstream sources stay in the cache.
import fs from "node:fs";
import { bindModuleSource, prepareGraph } from "./resource-files.ts";
import path from "node:path";
import { buildSync } from "esbuild";
import type { SpawnSyncReturns } from "node:child_process";
import { webArguments } from "../freeze.ts";
import { decode } from "../../../src/zx/format.ts";
import { usesPage, webBindings } from "../../../src/platform/web/execution.ts";

import {
  countedAssertions,
  rawCompletion,
  rawEvalErrorMessage,
  rawEvalErrorProgram,
  referenceScript,
  test262Count,
  scriptHarness,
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
  documentHost?: Record<string, { count: number } | { error: string }>;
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

// Test262's typed array helper enumerates argument factories at load time.
// Without V8's immutable buffers it silently omits one factory even in tests
// whose own feature list only mentions TypedArray or SharedArrayBuffer.
export function referenceBufferFlags(item: ScriptCase): string[] {
  return item.immutable || item.includes?.includes("testTypedArray.js")
    ? ["--js-immutable-arraybuffer"]
    : [];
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
  const errorImport = `import {Test262Error} from "./test262-sta.js";\n`;
  function compare(item: Fixture, upstream = false): Result {
    if (
      item.module &&
      item.throws &&
      (!upstream ||
        !item.dependencies ||
        item.async ||
        item.includes?.length !== 0 ||
        item.resource ||
        item.raw ||
        !["TypeError", "RangeError", "ReferenceError", "Test262Error"].includes(
          item.throws
        ))
    ) {
      throw Error("Unsupported Test262 module evaluation case");
    }
    if (!item.dependencies) {
      return runCase(item, upstream);
    }
    // Keep relative module names and self imports intact, with no files left
    // over for the next case that intentionally imports a missing module.
    const folder = fs.mkdtempSync(path.join(scratch, "graph-"));
    try {
      if (item.module && item.throws) {
        // Import the same Test262Error in the entry and the observing module.
        // Leave dependency sources untouched, including top-level await.
        const file = prepareGraph(
          folder,
          item.id,
          item.dependencies,
          errorImport + item.source
        );
        fs.writeFileSync(
          path.join(path.dirname(file), "test262-sta.js"),
          corpus.harness["harness/sta.js"] + "\nexport {Test262Error};\n",
          { flag: "wx" }
        );
        return runCase(item, upstream, file);
      }
      const graph = item.moduleSourceGraph
        ? bindModuleSource(item.id, item.source, item.dependencies)
        : { source: item.source, dependencies: item.dependencies };
      const file = prepareGraph(
        folder,
        item.id,
        graph.dependencies,
        item.resource ? item.source : undefined
      );
      return runCase(item, upstream, file, graph.source);
    } finally {
      fs.rmSync(folder, { recursive: true, force: true });
    }
  }
  function runCase(
    item: Fixture,
    upstream: boolean,
    entry?: string,
    targetSource = item.source
  ): Result {
    const { id, source, includes } = item;
    if (
      item.collector &&
      (!upstream ||
        !includes ||
        entry ||
        item.async ||
        item.raw ||
        item.module ||
        item.throws)
    ) {
      throw Error("Test262 collection requires a synchronous Script");
    }
    const evaluationError = item.module ? item.throws : undefined;
    if (item.raw && (!upstream || includes || entry || item.async || item.throws)) {
      throw Error("Raw Test262 inputs require a standalone synchronous program");
    }
    const helpers = includes && scriptHarness(corpus.harness, includes);
    // Use the Script grammar for Test262 function bodies so ordinary
    // functions can still use await as an identifier.
    const file =
      entry ??
      path.join(scratch, upstream && item.raw !== "module" ? "case.js" : "case.mjs");
    const rawNegative = item.raw === "eval-error";
    let expectedMessage: string | undefined;
    let expected: string | undefined;
    let reference: string | undefined;
    const referenceErrors: string[] = [];
    // Choose the polyfill bundle by the upstream feature declaration before
    // execution.
    const useCoreJs =
      upstream &&
      /^features:\s*\[[^\]]*\b(?:await-dictionary|iterator-chunking|iterator-includes|Math\.sumPrecise)\b/m.test(
        source.split("---*/", 1)[0]
      );
    const node = [
      "--max-old-space-size=192",
      ...(upstream ? referenceBufferFlags(item) : []),
      ...(entry ? ["--experimental-vm-modules"] : []),
      ...(item.collector ? ["--expose-gc"] : []),
      worker,
      "reference",
      ...(useCoreJs ? [references.builtins] : [])
    ];
    // Resource types, deferred evaluation and ShadowRealm imports need the
    // specification interpreter’s module loader.
    // Their metadata selects one reference before any code is executed.
    type Engine = [string | undefined, string, string[], number];
    const spec: Engine = [
      "engine262",
      references.node,
      ["--max-old-space-size=512", references.engine262],
      20000
    ];
    const engines: Engine[] = [];
    if (!upstream) {
      engines.push([undefined, process.execPath, node, 5000]);
    } else if (item.moduleSourceGraph) {
      engines.push([
        undefined,
        references.node,
        ["--permission", `--allow-fs-read=${worker}`, worker, "module-source"],
        5000
      ]);
    } else if (item.workerAgent) {
      engines.push([undefined, references.node, node, 15000]);
    } else if (item.htmlDDA || item.canBlock === false) {
      const result = references.documentHost?.[id];
      if (
        result &&
        "count" in result &&
        Number.isSafeInteger(result.count) &&
        result.count >= 0
      ) {
        expected = String(result.count);
        reference = "chromium";
      } else {
        referenceErrors.push(
          result && "error" in result ? result.error : "Missing Window reference"
        );
      }
    } else if (item.raw) {
      engines.push([
        undefined,
        references.node,
        [
          "--max-old-space-size=192",
          "--experimental-vm-modules",
          worker,
          "raw",
          item.raw
        ],
        5000
      ]);
    } else if (item.resource || item.specGraph) {
      engines.push(spec);
    } else {
      engines.push([useCoreJs ? "core-js" : undefined, references.node, node, 5000]);
      if (!entry && !item.canBlock && !item.timerAgent && !item.collector) {
        engines.push(["jsc", references.jsc, [worker, "reference"], 5000]);
        if (!item.async) {
          engines.push(spec);
        }
      }
    }
    const input = item.raw
      ? source
      : JSON.stringify(
          helpers
            ? {
                source: item.resource ? source : referenceScript(item),
                resource: item.resource,
                specGraph: item.specGraph,
                moduleSourceIntrinsic: item.moduleSourceIntrinsic,
                immutable: item.immutable || includes.includes("testTypedArray.js"),
                strict: item.strict,
                helpers,
                async: item.async,
                timerAgent: item.timerAgent,
                workerAgent: item.workerAgent,
                collector: item.collector,
                evaluationError,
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
        const output = requireCommand(executable, args, input, timeout);
        if (rawNegative) {
          expectedMessage = rawEvalErrorMessage(output);
          expected = "1";
        } else {
          expected = item.raw ? rawCompletion(output) : output.replace(/\n$/, "");
        }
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
        ? "const $262 = {evalScript: runScript, createRealm() {return {global: createRealm()};}};"
        : "";
    const body = evaluationError
      ? `${errorImport}${countedAssertions(corpus.harness["harness/assert.js"])}
      export async function main() {
        try {
          await import(${JSON.stringify("./" + path.basename(id))});
        } catch (error) {
          assert.throws(${evaluationError}, () => { throw error; });
          print(__checks);
          return;
        }
        throw new Test262Error("Module evaluation completed without an exception");
      }`
      : rawNegative
        ? rawEvalErrorProgram(source)
        : item.raw
          ? source
          : includes
            ? scriptProgram(
                { ...item, source: targetSource },
                scriptHarness(corpus.harness, includes, "ziran")
              )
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
    const collectorImport = item.collector
      ? `import { __collectHeap } from ${JSON.stringify("./" + path.relative(path.dirname(file), path.join(import.meta.dirname, "collector.c")))};\n`
      : "";
    fs.writeFileSync(
      file,
      item.raw && !rawNegative
        ? body
        : `import { print, createRealm, runScript } from "ziran";\n` +
            collectorImport +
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
      if (page && usesPage(webBindings(decode(result.stdout)))) {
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
        const output = run();
        let observed: string;
        if (rawNegative) {
          const message = rawEvalErrorMessage(output);
          if (expectedMessage !== undefined && message !== expectedMessage) {
            throw Error(`Unexpected EvalError message ${JSON.stringify(message)}`);
          }
          observed = "1";
        } else {
          observed = item.raw ? rawCompletion(output) : output.replace(/\n$/, "");
        }
        if (upstream) {
          observed = test262Count(observed, !!item.async);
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
        (upstream &&
          !item.raw &&
          !evaluationError &&
          !item.collector &&
          !item.async &&
          result.status === 1 &&
          /^\d+\n$/.test(output))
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
          ...(upstream &&
          !item.raw &&
          !evaluationError &&
          !item.collector &&
          !item.async
            ? ["--test262-sync"]
            : []),
          ...(upstream && item.async && documentHost ? ["--test262-async"] : []),
          ...(upstream && item.workerAgent && documentHost ? ["--test262-worker"] : []),
          // Test262's host has shared memory, which a page only has in isolation.
          ...(upstream &&
          documentHost &&
          (item.canBlock === false ||
            item.workerAgent ||
            /SharedArrayBuffer/.test(body))
            ? ["--test262-isolated"]
            : [])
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
