import { deepStrictEqual } from "node:assert/strict";
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

// The console adapter targets this Node release independently of Test262's engines.
const version = "22.24.0";
const root = path.resolve(import.meta.dirname, "../..");
const cases = {
  console: `if (globalThis.console !== console) throw new Error("console identity");
const log = console.log;
log("detached");
function local() { const console = {log: () => "shadowed"}; return console.log(); }
log(local());`,
  log: `console.log();
console.log("Hello World");
console.log({ a: 1, b: "x" }, [1, "x", [2]], -0, 123n, Symbol("x"));
console.log(new Map([[1,2]]), new Set([1,2]));
console.log("%s %d %i %f %j %o %O %c %%", "foo", "2", "3px", "4.5px", {a:1}, [1], {b:2}, "color:red", 7);
console.log("%s %s %s %d %i %f", {a:{b:1}}, [1,[2]], -0, 12n, "0xff", 15n);
console.log("%s %% %s", "end");
console.log("%q %s %%", "substitution", 5);
console.log("%s %d", "foo", Symbol("x"));
function named() {}
class Example {}
console.log(named, Example, () => 1);
console.log("%o", named);
console.log("%o", () => 1);
console.log("%s", {toString(){return "custom";}});
console.log([1,,2], [], {a: [1,[2,[3]]]}, {a:{b:{c:{}}}});
console.log("%j", undefined);
console.log("%j", {a:undefined});
console.log({[Symbol("a")]:1});
console.log({ a: undefined, b:true, c:null });
const cycle = {x: 1, self: null};
Object.defineProperty(cycle, "self", {value: cycle, enumerable: true});
console.log(cycle);
console.log("%j", cycle);
console.log({ get x() { throw new Error("getter"); } });`,
  info: `console.info([1,2,3,4,5,6,7,8,9,10]);
console.info(["hello","a","b","c","d","e","f","g"]);
console.info({"bad key": "a'b", x: "line\\nbreak", y: "a'b\\\"c"});
console.info("null\\0byte 😀");`,
  debug: `console.debug({a:{b:{c:{d:1}}}});
console.debug("%o", {a:{b:{c:{d:1}}}});
console.debug({x:"a".repeat(62)});
console.debug({x:"a".repeat(63)});
console.debug({hello:"abcdefghijklmnopqrstuvwxyz", nested:{foo:"abcdefghijklmnopqrstuvwxyz",bar:1}});`,
  warn: `console.warn("%s: %d", "warning", -0);`,
  error: `console.error("failure", {reason:"oops"});`
};

export function consoleCases(
  language: "ts" | "js",
  scratch: string,
  env: NodeJS.ProcessEnv,
  compiler = "build/ziran-compile",
  runner = "build/ziran-run",
  sourceRoot = root
) {
  if (process.versions.node !== version) {
    throw Error(`Console differential requires Node ${version}`);
  }
  const options = {
    cwd: root,
    env: { ...env, ZIRAN_ROOT: sourceRoot },
    encoding: "utf8",
    timeout: 60000
  } as const;
  return Object.entries(cases).map(([key, source]) => {
    const feature = key === "console" ? "library/console" : `library/console.${key}`;
    const id = `console/${key}`;
    const file = path.join(scratch, `console-${key}.${language}`);
    const image = path.join(scratch, `console-${key}.zx`);
    fs.writeFileSync(file, source);
    try {
      const expected = spawnSync(
        process.execPath,
        ["--input-type=module", "-e", source],
        options
      );
      if (expected.status !== 0) {
        throw Error(expected.stderr || String(expected.error));
      }
      const build = spawnSync(compiler, ["build", file, "-o", image], options);
      const actual = build.status === 0 ? spawnSync(runner, [image], options) : build;
      if (
        actual.status === 0 &&
        actual.stdout === expected.stdout &&
        actual.stderr === expected.stderr
      ) {
        return { id, feature, status: "pass" as const, backends: { zx: "pass" } };
      }
      const streams = ({ stdout, stderr, status, error }: typeof actual) => ({
        stdout,
        stderr,
        status,
        error: String(error ?? "")
      });
      return {
        id,
        feature,
        status: "fail" as const,
        backends: { zx: "fail" },
        detail: JSON.stringify({ expected: streams(expected), actual: streams(actual) })
      };
    } finally {
      for (const name of [
        file,
        image,
        ...[".d.ts", ".h", ".lua", ".pyi"].map((ext) => image + ext)
      ]) {
        fs.rmSync(name, { force: true });
      }
    }
  });
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  for (const language of ["js", "ts"] as const) {
    const results = consoleCases(language, path.join(root, "build"), process.env);
    const failed = results.filter((row) => row.status !== "pass");
    console.log(language, results.length - failed.length, "/", results.length, failed);
    if (failed.length) {
      process.exitCode = 1;
    }
  }
}

// Run one complete image per language through every execution backend. The
// suite hooks above use their own frozen binaries for per-member scoring.
if (
  process.argv[1] === fileURLToPath(import.meta.url) &&
  process.argv.includes("--backends")
) {
  const { buildSync } = await import("esbuild");
  const base = path.join(root, "build/console-backend");
  const image = base + ".zx";
  const native = base + ".native";
  const web = base + ".mjs";
  const source = Object.values(cases).join("\n");
  const run = (command: string, ...args: string[]) => {
    const result = spawnSync(command, args, {
      cwd: root,
      env: { ...process.env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 120000
    });
    if (result.status !== 0) {
      throw Error(result.stderr || String(result.error));
    }
    return [result.stdout, result.stderr];
  };
  const expected = run(process.execPath, "--input-type=module", "-e", source);
  const files = [
    native,
    web,
    base + ".js",
    base + ".ts",
    ...["", ".d.ts", ".h", ".pyi", ".lua"].map((ext) => image + ext)
  ];
  if (files.some((file) => fs.existsSync(file))) {
    throw Error("Console backend test outputs already exist");
  }
  try {
    buildSync({
      stdin: {
        contents: `import fs from 'node:fs';
      import {decode} from './src/zx/format.ts';
      import {installReader} from './src/zx/reader.ts';
      import reader from './build/zx-reader.wasm';
      import {Runtime} from './src/platform/web/runtime.ts';
      installReader(reader);
      const program=decode(fs.readFileSync(process.argv[2]));
      if (process.argv[3] === 'inspect') {
        const ids = program.modules.map(m => program.strings[m.id]);
        const adapter = program.modules.find(m => program.strings[m.id].endsWith('/javascript/console.c'));
        const methods = adapter ? adapter.exports.map(e => program.strings[e.name])
          .filter(name => ['log','info','debug','warn','error'].includes(name)).sort() : [];
        process.stdout.write(JSON.stringify({ids, methods}));
      } else await new Runtime(program,{
        write(t,k){process.stdout.write(k==='line'?t+'\\n':t)},
        writeError(t){process.stderr.write(t)}
      }).start();`,
        resolveDir: root
      },
      bundle: true,
      platform: "node",
      format: "esm",
      target: "es2022",
      loader: { ".wasm": "binary" },
      outfile: web
    });
    for (const language of ["js", "ts"]) {
      const file = base + "." + language;
      // Keep size checks outside the public member inventory. A single
      // string has no substitutions, even with percent directives or NUL.
      for (const [snippet, methods] of [
        ['console.log("Hello World");', []],
        [
          'globalThis.console["log"]("%s %% \\0 😀"); console.info("i"); console.debug("d");',
          []
        ],
        ["console.log({ answer: 42 });", ["log"]],
        ["console.info(1); console.debug(-0);", ["debug", "info"]],
        [
          'const c = console; c.log("alias"); c.warn("warn");',
          ["debug", "error", "info", "log", "warn"]
        ],
        ['console["warn"]("warning");', ["warn"]],
        ['const report = console.error; report("failure");', ["error"]],
        [
          'const saved = console.log; console.log = () => saved("changed"); console.log("original");',
          ["log"]
        ]
      ] as const) {
        fs.writeFileSync(file, snippet);
        run("build/ziran-compile", "build", file, "-o", image);
        const output = run(process.execPath, "--input-type=module", "-e", snippet);
        deepStrictEqual(run("build/zx-core", image), output);
        deepStrictEqual(run(process.execPath, web, image), output);
        const linked = JSON.parse(run(process.execPath, web, image, "inspect")[0]);
        deepStrictEqual(linked.methods, methods);
        if (!methods.length) {
          const bytes = fs.statSync(image).size;
          if (linked.ids.length !== 1 || bytes >= 1024) {
            throw Error(
              `${language} literal console linked ${linked.ids} in ${bytes} bytes`
            );
          }
          run(
            "build/ziran-compile",
            "build",
            image,
            "--target",
            "native",
            "-o",
            native
          );
          deepStrictEqual(run(native), output);
          console.log(language, snippet, bytes, "bytes");
        }
      }
      fs.writeFileSync(file, source);
      run("build/ziran-compile", "build", file, "-o", image);
      run("build/ziran-compile", "build", image, "--target", "native", "-o", native);
      for (const [backend, command, ...args] of [
        ["core", "build/zx-core", image],
        ["native", native],
        ["web", process.execPath, web, image]
      ]) {
        deepStrictEqual(run(command, ...args), expected);
        console.log(language, backend, "matched Node stdout and stderr");
      }
    }
  } finally {
    for (const file of files) {
      fs.rmSync(file, { force: true });
    }
  }
}
