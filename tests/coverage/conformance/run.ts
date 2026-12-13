import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { parseArgs } from "node:util";
import { buildSync } from "esbuild";
import { nativeCompiler } from "../native.ts";
import { generate, interactions, invalid } from "./programs.ts";

const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
process.chdir(root);
const { values } = parseArgs({
  options: {
    seed: { type: "string", default: "262" },
    limit: { type: "string" },
    all: { type: "boolean" },
    iterations: { type: "string", default: "128" },
    output: { type: "string" },
    "require-complete": { type: "boolean" }
  }
});

function integer(value: string, min = 1) {
  const n = Number(value);
  if (!Number.isSafeInteger(n) || n < min || n > 0xffffffff) {
    throw Error(`Invalid integer: ${value}`);
  }
  return n;
}

if (values.all && values.limit) {
  throw Error("Choose --all or --limit");
}
const seed = integer(values.seed, 0),
  limit = values.all ? 0 : integer(values.limit ?? "256"),
  iterations = integer(values.iterations);
const sources = JSON.parse(fs.readFileSync(path.join(here, "sources.json"), "utf8"));
const checker = "node_modules/typescript-reference/lib/tsc.js";
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-conformance-"));
const compiler = path.join(scratch, "ziran-compile");
const runner = path.join(scratch, "ziran-run");
const worker = path.join(scratch, "execute.mjs");
const cc = process.env.CC ?? "cc";
const builtins = path.join(scratch, "reference-builtins.js");

type Fixture = { id: string; source: string };
type Result = {
  id: string;
  status: "pass" | "fail" | "unresolved";
  detail?: string;
  source?: string;
  backends?: Record<string, string>;
  expected?: string;
  observed?: string;
};
type Profile = { excluded?: Record<string, number>; eligible?: number };
type Sample = Profile & { cases: Fixture[] };
type Corpus = {
  html: { id: string; expected: string }[];
  css: { id: string; value: string; valid: boolean; expected: string | null }[];
  test262: Sample;
  typescript: Sample;
  harness: Record<string, string>;
};
const suites: {
  name: string;
  passed: number;
  selected: number;
  results: Result[];
  total: number;
  excluded: Record<string, number>;
  eligible: number;
  failed: number;
  unresolved: number;
}[] = [];

function record(name: string, results: Result[], profile: Profile = {}) {
  if (
    !results.length ||
    new Set(results.map((row) => row.id)).size !== results.length
  ) {
    throw Error(`Empty or duplicated ${name} cases`);
  }
  const { excluded = {}, eligible = results.length } = profile;
  const passed = results.filter((r) => r.status === "pass").length;
  const failed = results.filter((r) => r.status === "fail").length;
  const unresolved = results.length - passed - failed;
  const total = eligible + Object.values(excluded).reduce((n, x) => n + x, 0);
  console.log(
    `${name}  ${passed} passed, ${failed} failed, ${unresolved} unresolved, ${eligible - results.length} unsampled`
  );
  suites.push({
    name,
    total,
    excluded,
    eligible,
    selected: results.length,
    passed,
    failed,
    unresolved,
    results
  });
}

function command(executable: string, args: string[], input?: string, timeout = 10000) {
  const result = spawnSync(executable, args, {
    input,
    timeout,
    killSignal: "SIGKILL",
    maxBuffer: 4 * 1024 * 1024,
    env: { ...process.env, ZIRAN_ROOT: root, GOMAXPROCS: "2" }
  });
  if (result.error) {
    throw result.error;
  }
  if (result.signal) {
    throw Error(`${path.basename(executable)} terminated by ${result.signal}`);
  }
  return result;
}

function requireCommand(
  executable: string,
  args: string[],
  input?: string,
  timeout = 120000
) {
  const result = command(executable, args, input, timeout);
  if (result.status !== 0) {
    throw Error(
      result.stderr.toString() ||
        result.stdout.toString() ||
        `${executable} exited ${result.status}`
    );
  }
  return result.stdout.toString();
}

function detail(error: unknown) {
  const message = error instanceof Error ? error.message : String(error);
  return message
    .replaceAll(scratch, "<case>")
    .replaceAll(root + "/", "")
    .trim()
    .slice(0, 320);
}

function probe(suite: string, file: string, dependencies: string[]) {
  const output = path.join(scratch, suite);
  requireCommand(cc, [
    "-std=gnu11",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Isrc",
    `tests/coverage/${suite}/${file}.c`,
    ...dependencies.map((d) => `src/ui/${suite}/${d}.c`),
    "-lm",
    "-o",
    output
  ]);
  return output;
}

function webTests(corpus: Corpus, html: string, css: string) {
  record(
    "html",
    corpus.html.map(({ id, expected }) => {
      try {
        const actual = requireCommand(html, ["text", "p"], id, 3000);
        if (actual === expected) {
          return { id, status: "pass" };
        }
        return { id, status: "fail", expected, observed: actual };
      } catch (error) {
        return { id, status: "fail", detail: detail(error) };
      }
    })
  );
  record(
    "css",
    corpus.css.map(({ id, value, valid, expected }) => {
      try {
        const color = JSON.parse(requireCommand(css, [value], undefined, 3000));
        const channels = /^rgba?\(([\d., ]+)\)$/.exec(expected);
        let pass = color.accepted === valid;
        if (pass && channels) {
          const [r, g, b, a = 1] = channels[1].split(",").map(Number);
          const observed = [...color.rgb, color.alpha];
          pass = [r, g, b, a * 255].every((n, i) => Math.abs(n - observed[i]) <= 1);
        }
        return {
          id,
          status: pass ? "pass" : "fail",
          comparison: channels ? "channels" : "validity",
          ...(!pass
            ? {
                detail: `${value} expected ${expected ?? "invalid"}, got ${color.accepted ? JSON.stringify(color) : "invalid"}`
              }
            : {})
        };
      } catch (error) {
        return { id, status: "fail", detail: detail(error) };
      }
    })
  );
}

function typeTests(profile: Sample) {
  const file = path.join(scratch, "case.ts");
  const config = path.join(scratch, "tsconfig.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      compilerOptions: {
        target: "ESNext",
        module: "ESNext",
        moduleResolution: "bundler",
        noEmit: true,
        strict: true,
        types: [],
        lib: ["ESNext"],
        skipLibCheck: true
      },
      files: ["case.ts"]
    })
  );
  function compare({ id, source }: Fixture, negative = false): Result {
    fs.writeFileSync(file, source);
    const ref = command(process.execPath, [checker, "-p", config, "--pretty", "false"]);
    const output = ref.stdout.toString() + ref.stderr.toString();
    const expected =
      ref.status === 0
        ? "accept"
        : /case\.ts\(\d+,\d+\): error (TS\d+):/.exec(output)?.[1];
    if (!expected || (negative && expected === "accept")) {
      throw Error(`Invalid TypeScript reference for ${id} ${detail(output)}`);
    }
    try {
      const actual = command(compiler, ["check", file]);
      const diagnostic = actual.stderr.toString() + actual.stdout.toString();
      const observed =
        actual.status === 0
          ? "accept"
          : (/\b(TS\d+):/.exec(diagnostic)?.[1] ?? "unclassified rejection");
      return {
        id,
        status: observed === expected ? "pass" : "fail",
        expected,
        observed,
        ...(observed !== expected && diagnostic ? { detail: detail(diagnostic) } : {})
      };
    } catch (error) {
      return { id, status: "fail", expected, detail: detail(error) };
    }
  }
  record(
    "invalid",
    Object.entries(invalid).map(([id, source]) => compare({ id, source }, true))
  );
  record(
    "typescript",
    profile.cases.map((item) => compare(item)),
    profile
  );
}

// Keep the Test262 engine independent of the Node installation used to run
// the compiler tools, generated programs and portable Ziran interpreter.
function prepareReference() {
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
    stdin: {
      contents: `require("core-js/configurator")({usePolyfill: ["Iterator.prototype.chunks", "Math.sumPrecise"]});
        require("core-js/modules/es.iterator.chunks");
        require("core-js/modules/es.math.sum-precise");`,
      resolveDir: root
    },
    bundle: true,
    format: "iife",
    outfile: builtins
  });
  return executable as string;
}

function runtimeTests(
  corpus: Corpus,
  build: ReturnType<typeof nativeCompiler>,
  test262Node: string
) {
  const file = path.join(scratch, "case.mjs"),
    image = path.join(scratch, "case.zx");
  function compare({ id, source }: Fixture, upstream = false): Result {
    let expected: string;
    // Choose the reference by the upstream feature declaration before execution.
    const useCoreJs =
      upstream &&
      /^features:\s*\[[^\]]*\b(?:iterator-chunking|Math\.sumPrecise)\b/m.test(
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
      return { ...fixture, status: "unresolved", detail: detail(error) };
    }
    const body = upstream
      ? `const $262 = {createRealm() {return {global: createRealm()};}};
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
        status: "fail",
        backends: { compiler: "fail" },
        detail: detail(error)
      };
    }
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    function check(name: string, run: () => string) {
      try {
        const observed = run().replace(/\n$/, "");
        if (observed !== expected) {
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
    return {
      ...fixture,
      expected,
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
  record(
    "interactions",
    Object.entries(interactions).map(([id, source]) => compare({ id, source }))
  );
  record(
    "random",
    Array.from({ length: iterations }, (_, i) => compare(generate(seed, i)))
  );
  record(
    "test262",
    corpus.test262.cases.map((item) => compare(item, true)),
    corpus.test262
  );
}

function fingerprint(files: string[]) {
  const hash = createHash("sha256");
  for (const file of files.sort()) {
    hash
      .update(file.replace(scratch, "<build>") + "\0")
      .update(createHash("sha256").update(fs.readFileSync(file)).digest());
  }
  return hash.digest("hex");
}

// A concurrent build may replace the shared tools. Bind every trial to the
// same freshly built compiler, runtime object, portable bundle and probes.
function prepare() {
  requireCommand(
    "make",
    ["-s", "-j1", "build/ziran-compile", "build/ziran-run"],
    undefined,
    600000
  );
  fs.copyFileSync("build/ziran-compile", compiler);
  fs.copyFileSync("build/ziran-run", runner);
  const control = path.join(scratch, "control.ts");
  fs.writeFileSync(control, "const n: number = 42;");
  requireCommand(compiler, ["check", control]);
  fs.writeFileSync(control, "const n: number = 'wrong';");
  const rejection = command(compiler, ["check", control]);
  if (rejection.status === 0 || !rejection.stderr.toString().includes("TS2322:")) {
    throw Error("Type checker failed its negative control");
  }
  buildSync({
    entryPoints: [path.join(here, "execute.ts")],
    bundle: true,
    format: "esm",
    platform: "node",
    outfile: worker
  });
  const html = probe("html", "markup", [
    "document",
    "reflection",
    "storage",
    "tokenizer",
    "references"
  ]);
  const css = probe("css", "color", ["color", "numeric", "syntax"]);
  const build = nativeCompiler(root, scratch, requireCommand, compiler);
  return { html, css, build };
}

try {
  const test262Node = prepareReference();
  const data = path.join(scratch, "corpus.json");
  requireCommand(
    "python3",
    [path.join(here, "corpus.py"), data, String(seed), String(limit)],
    undefined,
    3600000
  );
  const corpus: Corpus = JSON.parse(fs.readFileSync(data, "utf8"));
  const version = requireCommand(process.execPath, [checker, "--version"]).trim();
  if (version !== `Version ${sources.typescript.version}`) {
    throw Error(`Unexpected checker ${version}`);
  }
  const base = requireCommand("git", ["rev-parse", "HEAD"]).trim();
  const modified = requireCommand("git", [
    "status",
    "--porcelain",
    "--untracked-files=all",
    "--",
    "src",
    "Makefile",
    "tests/coverage/conformance",
    "tests/coverage/native.ts",
    "tests/coverage/html/markup.c",
    "tests/coverage/css/color.c"
  ])
    .trim()
    .split("\n")
    .filter(Boolean).length;
  const adapters = [
    "tests/coverage/native.ts",
    ...fs
      .readdirSync(here)
      .filter((file) => /\.(ts|py|json)$/.test(file))
      .map((file) => path.relative(root, path.join(here, file)))
  ];
  const { html, css, build } = prepare();
  const files = [
    ...adapters,
    builtins,
    compiler,
    runner,
    worker,
    html,
    css,
    path.join(scratch, "runtime.o")
  ];
  const inputs = fingerprint(files);
  webTests(corpus, html, css);
  typeTests(corpus.typescript);
  runtimeTests(corpus, build, test262Node);
  const stable = inputs === fingerprint(files);
  const report = {
    base,
    inputs,
    modified,
    stable,
    measured: new Date().toISOString(),
    node: process.version,
    seed,
    limit,
    iterations,
    sources,
    suites
  };
  if (values.output) {
    fs.writeFileSync(values.output, JSON.stringify(report, null, 2) + "\n");
  }
  if (!stable) {
    throw Error("Inputs changed during measurement. Rerun before publishing.");
  }
  if (values["require-complete"] && suites.some((s) => s.passed !== s.selected)) {
    process.exitCode = 1;
  }
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
