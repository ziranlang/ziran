// Shared strict-function Test262 adapter. Upstream sources stay in the cache.
import fs from "node:fs";
import path from "node:path";
import { buildSync } from "esbuild";
import type { SpawnSyncReturns } from "node:child_process";

type Fixture = { id: string; source: string };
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
type Adapter = {
  scratch: string;
  compiler: string;
  runner: string;
  worker: string;
  test262Node: string;
  builtins: string;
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

// Keep the Test262 engine independent of the Node installation used to run
// the compiler tools, generated programs and portable Ziran interpreter.
export function prepareReference(
  root: string,
  builtins: string,
  requireCommand: RequireCommand
) {
  const sources = JSON.parse(
    fs.readFileSync(path.join(import.meta.dirname, "sources.json"), "utf8")
  );
  const pin = sources.test262;
  const [executable, version] = JSON.parse(
    requireCommand(
      "npm",
      [
        "exec",
        "--yes",
        "--prefer-offline",
        `--package=node@${pin.node}`,
        "--",
        "node",
        "-p",
        "JSON.stringify([process.execPath, process.versions.node])"
      ],
      undefined,
      300000
    )
  );
  const coreJs = JSON.parse(
    fs.readFileSync("node_modules/core-js/package.json", "utf8")
  );
  if (version !== pin.node || coreJs.version !== pin.coreJs) {
    throw Error(
      `Unexpected Test262 dependencies: Node ${version}, core-js ${coreJs.version}`
    );
  }
  buildSync({
    entryPoints: [path.join(root, "tests/coverage/conformance/reference.cjs")],
    bundle: true,
    format: "iife",
    outfile: builtins
  });
  return executable as string;
}

export function runtimeAdapter({
  scratch,
  compiler,
  runner,
  worker,
  test262Node,
  builtins,
  corpus,
  build,
  command,
  requireCommand,
  detail
}: Adapter) {
  const file = path.join(scratch, "case.mjs"),
    image = path.join(scratch, "case.zx");
  function compare({ id, source }: Fixture, upstream = false): Result {
    let expected: string | undefined;
    let referenceError: string | undefined;
    // Choose the reference by the upstream feature declaration before execution.
    const useCoreJs =
      upstream &&
      /^features:\s*\[[^\]]*\b(?:iterator-chunking|iterator-includes|Math\.sumPrecise)\b/m.test(
        source.split("---*/", 1)[0]
      );
    const fixture = upstream
      ? { id, ...(useCoreJs ? { reference: "core-js" } : {}) }
      : { id, source };
    try {
      expected = requireCommand(
        upstream ? test262Node : process.execPath,
        [
          "--max-old-space-size=192",
          worker,
          "reference",
          ...(useCoreJs ? [builtins] : [])
        ],
        JSON.stringify({ source, harness: upstream ? corpus.harness : undefined }),
        5000
      ).replace(/\n$/, "");
    } catch (error) {
      if (!upstream) {
        throw error;
      }
      // Still execute the unmodified test on every Ziran backend. A missing
      // oracle never receives differential credit, even if all assertions run.
      referenceError = detail(error);
    }
    const body = upstream
      ? `const $262 = {evalScript: eval, createRealm() {return {global: createRealm()};}};
      let __checks = 0;
      const assert = {sameValue(a, b, message) {
        if (!Object.is(a,b)) throw new Error('SameValue mismatch');
        __checks++;
      }};
      ${source}\nprint(__checks);`
      : source;
    fs.writeFileSync(
      file,
      `import { print, createRealm } from "ziran";\nexport function main() {\n${body}\n}\n`
    );
    try {
      const result = command(compiler, ["source", file]);
      if (result.status !== 0) {
        throw Error(result.stderr.toString() || "Compilation failed");
      }
      fs.writeFileSync(image, result.stdout);
    } catch (error) {
      return {
        ...fixture,
        expected,
        ...(referenceError === undefined
          ? { status: "fail" as const, backends: { compiler: "fail" } }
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
          if (!/^[1-9]\d*$/.test(observed) || !Number.isSafeInteger(+observed)) {
            throw Error(`Invalid assertion count ${JSON.stringify(observed)}`);
          }
          assertions[name] = +observed;
        }
        if (expected !== undefined && observed !== expected) {
          throw Error(`Observed ${JSON.stringify(observed)}`);
        }
        backends[name] = "pass";
      } catch (error) {
        backends[name] = "fail";
        errors.push(`${name} ${detail(error)}`);
      }
    }
    check("zx", () => requireCommand(runner, [image], undefined, 4000));
    check("portable", () =>
      requireCommand(
        process.execPath,
        ["--max-old-space-size=192", worker, "portable", image],
        undefined,
        5000
      )
    );
    check("native", () => requireCommand(build(image), [], undefined, 4000));
    if (referenceError !== undefined) {
      return {
        ...fixture,
        status: "unresolved",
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
        "assert.sameValue(NaN, NaN); assert.sameValue(-0, -0); assert.sameValue(6 * 7, 42);"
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
