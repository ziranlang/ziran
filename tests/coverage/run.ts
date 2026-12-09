import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import { compile, buildNative, buildCompiler } from "./compiler.ts";
import { encode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { cases as cssCases } from "./css/cases.ts";
import { cases as htmlCases } from "./html/cases.ts";
import { cases as tsCases, errors as tsErrors } from "./typescript/cases.ts";

type Feature = { id: string; category: string; name: string; url: string };
type Inventory = {
  suite: string;
  sources: {
    name: string;
    version: string;
    url: string;
    sha256: string;
    license: string;
  }[];
  features: Feature[];
  excluded: Feature[];
};
type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  detail?: string;
  backends?: Record<string, string>;
};
const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../..");
const args = process.argv.slice(2);
const selected = args[0] && !args[0].startsWith("--") ? args.shift()! : "all";
if (!["all", "html", "css", "typescript"].includes(selected)) {
  throw Error("Use html, css, typescript or all");
}
let output: string | undefined;
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--output" && args[i + 1]) {
    output = path.resolve(args[++i]);
  } else if (!["--json", "--require-complete"].includes(args[i])) {
    throw Error(`Unknown option: ${args[i]}`);
  }
}
if (output && (output === root || output.startsWith(root + path.sep))) {
  throw Error(
    "Write reports outside the source checkout (for example ~/.local/share/ziran/coverage/current.json)"
  );
}
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-coverage-"));
const env: NodeJS.ProcessEnv = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}

function command(executable: string, argv: string[]) {
  const result = spawnSync(executable, argv, {
    cwd: root,
    env,
    encoding: "utf8",
    timeout: 60000,
    maxBuffer: 4 * 1024 * 1024
  });
  if (result.error) {
    throw result.error;
  }
  if (result.signal) {
    throw Error(`${executable} terminated by ${result.signal}`);
  }
  return { ok: result.status === 0, stdout: result.stdout, stderr: result.stderr };
}

function requireCommand(executable: string, argv: string[]) {
  const result = command(executable, argv);
  if (!result.ok) {
    throw Error(
      `${executable} ${argv.join(" ")}\n${result.stderr.slice(-3000)}${result.stdout.slice(-3000)}`
    );
  }
  return result.stdout;
}

function inventory(suite: string): Inventory {
  const value = JSON.parse(
    fs.readFileSync(path.join(here, suite, "inventory.json"), "utf8")
  );
  if (
    value.$schema !== "../inventory.schema.json" ||
    value.suite !== suite ||
    !value.features?.length ||
    !value.sources?.length
  ) {
    throw Error(`Invalid inventory: ${suite}`);
  }
  const seen = new Set<string>();
  for (const feature of value.features) {
    if (
      !feature.id ||
      !feature.category ||
      !feature.name ||
      !URL.canParse(feature.url) ||
      seen.has(feature.id)
    ) {
      throw Error(`Invalid or duplicate inventory feature: ${feature.id}`);
    }
    seen.add(feature.id);
  }
  for (const source of value.sources) {
    if (!/^[a-f0-9]{64}$/.test(source.sha256) || !source.version) {
      throw Error(`Unpinned source: ${source.name}`);
    }
  }
  return value;
}

function nativeProbe(suite: string, source: string, dependencies: string[]) {
  const output = path.join(scratch, suite);
  requireCommand(process.env.CC ?? "cc", [
    "-std=gnu11",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Isrc",
    path.join(here, suite, source),
    ...dependencies,
    "-lm",
    "-o",
    output
  ]);
  return output;
}

function css(): Result[] {
  const probe = nativeProbe("css", "probe.c", [
    "src/ui/css/stylesheet.c",
    "src/ui/css/computed.c",
    "src/ui/css/selectors.c",
    "src/ui/css/values.c",
    "src/ui/css/declarations.c",
    "src/ui/css/typography.c",
    "src/ui/css/shadows.c",
    "src/ui/css/media.c",
    "src/ui/css/motion.c",
    "src/ui/css/motion_spec.c",
    "src/ui/css/motion_values.c"
  ]);
  return cssCases.map(([id, feature, text, expected, mode, inlineStyle]) => {
    const result = command(probe, [
      mode ?? "inline",
      text,
      ...(inlineStyle ? [inlineStyle] : [])
    ]);
    let detail = result.stderr.trim();
    let pass = false;
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass = Object.entries(expected).every(([key, value]) =>
        isDeepStrictEqual(actual[key], value)
      );
      if (!pass) {
        detail = `expected ${JSON.stringify(expected)}, observed ${JSON.stringify(Object.fromEntries(Object.keys(expected).map((key) => [key, actual[key]])))}`;
      }
    }
    return {
      id,
      feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    };
  });
}

function html(): Result[] {
  const probe = nativeProbe("html", "input.c", [
    "src/ui/text_input.c",
    "src/ui/range_values.c"
  ]);
  return htmlCases.map(({ id, feature }) => {
    const result = command(probe, [id]);
    const pass = result.ok && result.stdout.trim() === "true";
    return {
      id,
      feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail: result.stderr || result.stdout } : {}),
      backends: { native: pass ? "pass" : "fail" }
    };
  });
}

function typescript(reference: Inventory): Result[] {
  const version = JSON.parse(
    fs.readFileSync(
      fileURLToPath(import.meta.resolve("typescript-reference/package.json")),
      "utf8"
    )
  ).version;
  if (reference.sources[0].version !== version) {
    throw Error("Reference compiler changed; run npm run coverage:refresh");
  }
  const directory = path.join(scratch, "typescript");
  fs.mkdirSync(directory);
  fs.writeFileSync(path.join(directory, "package.json"), '{"type":"module"}\n');
  const sources = tsCases.map(([id, , source]) => {
    const filename = path.join(directory, id + ".ts");
    fs.writeFileSync(filename, 'import {print} from "ziran";\n' + source + "\n");
    return filename;
  });
  fs.writeFileSync(
    path.join(directory, "oracle.d.ts"),
    'declare module "ziran" { export function print(...values:unknown[]):void; }\n'
  );
  // Strict, current ESNext and ESM. No DOM, CommonJS, old targets or downlevel libraries.
  fs.writeFileSync(
    path.join(directory, "tsconfig.json"),
    JSON.stringify({
      compilerOptions: {
        target: "ESNext",
        module: "ESNext",
        moduleResolution: "bundler",
        strict: true,
        types: [],
        lib: ["ESNext"],
        outDir: "oracle",
        skipLibCheck: false
      },
      include: ["*.ts"]
    })
  );
  requireCommand(process.execPath, [
    path.join(root, "node_modules/typescript-reference/lib/tsc.js"),
    "-p",
    path.join(directory, "tsconfig.json")
  ]);
  const oracleModules = path.join(directory, "node_modules/ziran");
  fs.mkdirSync(oracleModules, { recursive: true });
  fs.writeFileSync(
    path.join(oracleModules, "package.json"),
    '{"type":"module","exports":"./index.js"}\n'
  );
  fs.writeFileSync(
    path.join(oracleModules, "index.js"),
    'export function print(...values){globalThis.coverageLines.push(values.map(String).join(" "));}\n'
  );
  fs.writeFileSync(
    path.join(directory, "oracle-run.js"),
    `const results={};for(const id of ${JSON.stringify(tsCases.map(([id]) => id))}){globalThis.coverageLines=[];const m=await import('./oracle/'+id+'.js');m.main();results[id]=globalThis.coverageLines.join('\\n');}console.log(JSON.stringify(results));\n`
  );
  const oracle = JSON.parse(
    requireCommand(process.execPath, [path.join(directory, "oracle-run.js")])
  );
  buildCompiler();
  requireCommand("make", ["-j1", "build/ziran-run"]);
  const results: Result[] = tsCases.map(([id, feature, , expected], index) => {
    if (oracle[id] !== expected) {
      throw Error(`Invalid oracle expectation for ${id}: ${oracle[id]} != ${expected}`);
    }
    const result: Result = { id, feature, status: "fail", backends: {} };
    try {
      const program = compile(sources[index]);
      const image = path.join(directory, id + ".zx");
      fs.writeFileSync(image, encode(program));
      const interpreted = command(path.join(root, "build/ziran-run"), [image]);
      result.backends!.zx =
        interpreted.ok && interpreted.stdout.trimEnd() === expected ? "pass" : "fail";
      const lines: string[] = [];
      try {
        new Runtime(program, { write: (text) => lines.push(text) }).start();
        result.backends!.portable = lines.join("\n") === expected ? "pass" : "fail";
      } catch (error) {
        result.backends!.portable = "fail";
        result.detail = String(error);
      }
      const binary = path.join(directory, id);
      buildNative(program, binary);
      const native = command(binary, []);
      result.backends!.native =
        native.ok && native.stdout.trimEnd() === expected ? "pass" : "fail";
      result.status = Object.values(result.backends!).every(
        (status) => status === "pass"
      )
        ? "pass"
        : "fail";
      if (result.status === "fail" && !result.detail) {
        result.detail = `ZX: ${interpreted.stderr.trim() || interpreted.stdout.trimEnd()}; native: ${native.stderr.trim() || native.stdout.trimEnd()}; expected ${expected}`;
      }
    } catch (error) {
      result.detail = String(error).replaceAll(directory, "<fixture>");
      result.backends = { compile: "fail" };
    }
    return result;
  });
  for (const [id, feature, source, diagnostic] of tsErrors) {
    const filename = path.join(directory, id + ".ts");
    fs.writeFileSync(filename, 'import {print} from "ziran";\n' + source + "\n");
    const config = path.join(directory, id + ".json");
    fs.writeFileSync(
      config,
      JSON.stringify({
        extends: "./tsconfig.json",
        compilerOptions: { noEmit: true },
        include: [id + ".ts", "oracle.d.ts"]
      })
    );
    const checked = command(process.execPath, [
      path.join(root, "node_modules/typescript-reference/lib/tsc.js"),
      "-p",
      config
    ]);
    if (checked.ok || !(checked.stdout + checked.stderr).includes(diagnostic)) {
      throw Error(`Reference checker did not reject ${id} with ${diagnostic}`);
    }
    let observed = "";
    try {
      compile(filename);
    } catch (error) {
      observed = String(error);
    }
    const pass = observed.includes(diagnostic);
    results.push({
      id,
      feature,
      status: pass ? "pass" : "fail",
      backends: { reference: "reject", ziran: pass ? "reject" : "fail" },
      ...(!pass
        ? {
            detail: `Expected rejection ${diagnostic}; observed ${observed.slice(0, 500) || "accepted"}`
          }
        : {})
    });
  }
  return results;
}

const percent = (n: number, total: number) =>
  total ? Number(((100 * n) / total).toFixed(2)) : 0;
try {
  const suites = [];
  for (const name of selected === "all" ? ["html", "css", "typescript"] : [selected]) {
    const reference = inventory(name);
    const results =
      name === "html" ? html() : name === "css" ? css() : typescript(reference);
    const ids = new Set(reference.features.map((feature) => feature.id));
    for (const result of results) {
      if (!ids.has(result.feature)) {
        throw Error(`Case ${result.id} refers to absent feature ${result.feature}`);
      }
    }
    const features = reference.features.map((feature) => {
      const cases = results.filter((result) => result.feature === feature.id);
      return {
        ...feature,
        status: cases.length
          ? cases.every((result) => result.status === "pass")
            ? "pass"
            : "fail"
          : "untested",
        cases: cases.map((result) => result.id)
      };
    });
    const categories = Object.fromEntries(
      [...new Set(features.map((feature) => feature.category))].map((category) => {
        const members = features.filter((feature) => feature.category === category);
        const tested = members.filter(
          (feature) => feature.status !== "untested"
        ).length;
        return [
          category,
          {
            total: members.length,
            tested,
            passing: members.filter((feature) => feature.status === "pass").length,
            failing: members.filter((feature) => feature.status === "fail").length,
            untested: members.length - tested,
            tested_percent: percent(tested, members.length)
          }
        ];
      })
    );
    let recognition: object | undefined;
    if (name === "css") {
      const body = ["values.c", "typography.c"]
        .map((name) => fs.readFileSync(path.join(root, "src/ui/css", name), "utf8"))
        .join("\n");
      const names = new Set(
        [...body.matchAll(/strcasecmp\(\s*p\s*,\s*"([^"]+)"\s*\)/g)].map(
          (match) => match[1]
        )
      );
      const properties = reference.features.filter(
        (feature) => feature.category === "properties"
      );
      const recognized = properties
        .filter((feature) => names.has(feature.name))
        .map((feature) => feature.name);
      recognition = {
        metric: "property names with implementation branches; partial value support",
        recognized: recognized.length,
        total: properties.length,
        percent: percent(recognized.length, properties.length),
        names: recognized
      };
    }
    const passed = results.filter((result) => result.status === "pass").length;
    const tested = features.filter((feature) => feature.status !== "untested").length;
    suites.push({
      name,
      sources: reference.sources,
      excluded: reference.excluded,
      summary: {
        features: features.length,
        tested_features: tested,
        untested_features: features.length - tested,
        tested_feature_percent: percent(tested, features.length),
        cases: results.length,
        passed,
        failed: results.length - passed,
        case_pass_percent: percent(passed, results.length),
        inventory_complete: features.every((feature) => feature.status === "pass")
      },
      categories,
      recognition,
      results,
      features
    });
  }
  const report = {
    format: 1,
    standards_conformance: "not established",
    generated_at: new Date().toISOString(),
    suites
  };
  if (output) {
    fs.mkdirSync(path.dirname(output), { recursive: true });
    fs.writeFileSync(output, JSON.stringify(report, null, 2) + "\n");
  }
  if (args.includes("--json")) {
    console.log(JSON.stringify(report, null, 2));
  } else {
    for (const suite of suites) {
      const s = suite.summary;
      console.log(
        `${suite.name}: ${s.passed}/${s.cases} behavior cases pass; ${s.failed} fail; ${s.tested_features}/${s.features} inventory features exercised (${s.tested_feature_percent}%); ${s.untested_features} untested. Full conformance not established.`
      );
      if (suite.recognition) {
        console.log("  CSS recognition: " + JSON.stringify(suite.recognition));
      }
      for (const result of suite.results.filter((result) => result.status === "fail")) {
        console.log(
          `  FAIL ${result.id}: ${result.detail?.replace(/\u001b\[[0-9;]*m/g, "").slice(0, 350)}`
        );
      }
    }
  }
  if (
    args.includes("--require-complete") &&
    suites.some((suite) => !suite.summary.inventory_complete)
  ) {
    process.exitCode = 1;
  }
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
