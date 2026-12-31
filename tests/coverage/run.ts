import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { fileURLToPath, pathToFileURL } from "node:url";
import { spawnSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import { once } from "node:events";
import { Worker } from "node:worker_threads";
import { buildSync } from "esbuild";
import { decode } from "../../src/zx/format.ts";
import type { prepareNatives } from "../../src/platform/web/native.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { cases as cssCases } from "./css/cases.ts";
import { cases as htmlCases } from "./html/cases.ts";
import { documents as htmlDocuments } from "./html/documents.ts";
import { markup as htmlMarkup } from "./html/markup.ts";
import { programs as htmlPrograms } from "./html/platform.ts";
import { freezeApiWorker } from "./javascript/api-worker.ts";
import { usesWebTransport } from "./typescript/probes.ts";
import { suite as tsSuite } from "./typescript/suite.ts";
import { referenceEngine } from "./conformance/adapter.ts";
import { prepareProfiles, runProfiles } from "./typescript/profiles.ts";
import {
  freeze,
  freezeCompiler,
  freezeImageReader,
  freezeWebEngine,
  typeScriptDrivers
} from "./freeze.ts";
import { cases as luaCases } from "./lua/cases.ts";
import { luaMeasurement } from "./lua/measurement.ts";
import { luaOracle } from "./lua/oracle.ts";
import { nativeBatch as luaNativeBatch, prepareHost } from "./lua/native.ts";
import { consoleCases } from "./console.ts";
import { javascript } from "./javascript/run.ts";
import { python } from "./python/run.ts";
import { runPyLibSuite } from "./pylibs/run.ts";
import { java } from "./java/run.ts";
import { go } from "./go/run.ts";
import { goStdlib } from "./go-stdlib/run.ts";
import { kotlin } from "./kotlin/run.ts";
import { pascalscript } from "./pascalscript/run.ts";
import { c } from "./c/run.ts";
import { direct2d } from "./direct2d/run.ts";
import { raylib } from "./raylib/run.ts";
import { transport } from "./tcpip/run.ts";
import { ip, json, xml } from "./standards/run.ts";
import { love } from "./love/run.ts";
import { three } from "./three/run.ts";
import { cui } from "./cui/run.ts";
import { components } from "./components/run.ts";
import {
  cases as numericCases,
  styleCases as numericStyleCases
} from "./css/numeric.ts";
import { cases as motionCases } from "./css/motion.ts";
import { cases as syntaxCases, styleCases as syntaxStyleCases } from "./css/syntax.ts";
import { cases as grammarCases } from "./css/grammar.ts";
import { cases as logicalCases } from "./css/logical.ts";
import { cases as colorCases, styleCases as colorStyleCases } from "./css/color.ts";
import { cases as supportsCases } from "./css/supports.ts";
import { cases as boxCases } from "./css/box.ts";
import {
  cases as gradientCases,
  styleCases as gradientStyleCases
} from "./css/gradient.ts";
import { cases as gridPlacementCases } from "./css/grid_place.ts";
import { styleCases as gridStyleCases } from "./css/grid_values.ts";
import { styleCases as treeSelectorCases } from "./css/tree_selectors.ts";
import { cases as decorationCases } from "./css/decoration.ts";
import { cases as computedGrammarCases } from "./css/computed_grammar.ts";
import { cases as fontCases } from "./css/font.ts";
import { cases as backgroundCases } from "./css/background.ts";
import { cases as cornerCases } from "./css/corner.ts";
import { cases as borderCases } from "./css/border.ts";
import { cases as gridCases } from "./css/grid.ts";
import {
  backendCounts,
  categoryCounts,
  percent,
  reportExpected,
  featureStatus,
  silentBackends
} from "./scoring.ts";
import { publish } from "./publish.ts";

type Feature = {
  id: string;
  category: string;
  name: string;
  url: string;
  reason?: string;
  count?: number;
};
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
  status: "pass" | "fail" | "unresolved";
  detail?: string;
  backends?: Record<string, string>;
};
const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../..");
const args = process.argv.slice(2);
const selected = args[0] && !args[0].startsWith("--") ? args.shift()! : "all";
const loadedDrivers =
  selected === "typescript" || selected === "all" ? typeScriptDrivers(root) : undefined;
const pyLibSuites = [
  "re",
  "pathlib",
  "collections",
  "datetime",
  "struct",
  "random",
  "requests",
  "numpy",
  "itertools",
  "argparse",
  "tkinter"
] as const;
const readerRunners: Record<string, string> = {
  txt: "txt/run.py",
  pdf: "pdf/run.py",
  docx: "standards/ooxml_readers.py",
  pptx: "standards/ooxml_readers.py",
  odt: "standards/odf_readers.py",
  odp: "standards/odf_readers.py"
};
const documentSuites = [
  ...Object.keys(readerRunners),
  "commonmark",
  "gfm",
  "csv",
  "tsv",
  "ods",
  "xlsx"
];
const formatSuites = [
  ...Object.keys(readerRunners),
  "compression",
  "commonmark",
  "gfm",
  "csv",
  "tsv",
  "yaml",
  "gnumeric",
  "ods",
  "xlsx"
];
const suiteNames = [
  "html",
  "css",
  "json",
  "ip",
  "glsl",
  "wgsl",
  "tcpip",
  "xml",
  ...formatSuites,
  "typescript",
  "javascript",
  "lua",
  "c",
  "java",
  "go",
  "go-stdlib",
  "kotlin",
  "pascalscript",
  "python",
  "love",
  "libgdx",
  "raylib",
  "raygui",
  "direct2d",
  "three",
  "marked",
  "xterm",
  "react",
  "react-native",
  "mui",
  "x-charts",
  "cui",
  ...pyLibSuites
];

function uiSuites(): string[] {
  const cards: string[] = JSON.parse(
    fs.readFileSync(path.join(here, "ui.json"), "utf8")
  );
  // The site scores React DOM from the React entry points.
  const suites = cards.filter((name) => name !== "react-dom");
  if (
    new Set(cards).size !== cards.length ||
    suites.some((name) => !suiteNames.includes(name))
  ) {
    throw Error("Duplicate or unknown UI coverage suite");
  }
  return suites;
}

if (
  ![...suiteNames, "formats", "documents", "ui", "all", "publish"].includes(selected)
) {
  throw Error(`Use ${suiteNames.join(", ")}, formats, documents, ui, all or publish`);
}
let output: string | undefined;
let formatInventoryOnly = false;
let javascriptLimit = 256;
let javascriptSeed = 262;
let only: string[] | undefined;
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--output" && args[i + 1]) {
    output = path.resolve(args[++i]);
  } else if (
    args[i] === "--inventory-only" &&
    (formatSuites.includes(selected) ||
      selected === "pascalscript" ||
      selected === "formats" ||
      selected === "documents")
  ) {
    formatInventoryOnly = true;
  } else if (args[i] === "--only" && args[i + 1]) {
    only = args[++i].split(",");
  } else if (
    selected === "javascript" &&
    ["--limit", "--seed"].includes(args[i]) &&
    args[i + 1]
  ) {
    const option = args[i];
    const value = Number(args[++i]);
    if (
      !Number.isSafeInteger(value) ||
      value < (option === "--seed" ? 0 : 1) ||
      value > 0xffffffff
    ) {
      throw Error(`Invalid ${option}: ${args[i]}`);
    }
    if (option === "--limit") {
      javascriptLimit = value;
    } else {
      javascriptSeed = value;
    }
  } else if (!["--json", "--require-complete"].includes(args[i])) {
    throw Error(`Unknown option: ${args[i]}`);
  }
}
if (output && (output === root || output.startsWith(root + path.sep))) {
  throw Error(
    "Write reports outside the source checkout (for example ~/.local/share/ziran/coverage/current.json)"
  );
}
// Generate relative imports from the same physical directory the compiler sees.
const scratch = fs.mkdtempSync(
  path.join(fs.realpathSync.native(os.tmpdir()), "ziran-coverage-")
);
const env: NodeJS.ProcessEnv = {
  ...process.env,
  ZIRAN_ROOT: root,
  HARMONY_DESKTOP_RECOVERY: "0"
};
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}

function command(
  executable: string,
  argv: string[],
  cwd = root,
  timeout = 60000,
  input = "",
  environment = env
) {
  const result = spawnSync(executable, argv, {
    cwd,
    env: environment,
    input,
    encoding: "utf8",
    timeout,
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

function requireCommand(
  executable: string,
  argv: string[],
  cwd = root,
  timeout = 60000
) {
  const result = command(executable, argv, cwd, timeout);
  if (!result.ok) {
    throw Error(
      `${executable} ${argv.join(" ")}\n${result.stderr.slice(-3000)}${result.stdout.slice(-3000)}`
    );
  }
  return result.stdout;
}

function shaders(language: string): Result[] {
  const script = path.join(here, "shaders/run.py");
  const args = [script, language, scratch];
  return JSON.parse(requireCommand("python3", args, root, 180000));
}

// The libGDX inventory comes from the same checksum-pinned JAR as its cases.
function libgdx() {
  // Keep per-stage hashes and failure diagnostics after scratch cleanup for
  // standalone runs. Each attempt owns a fresh directory beside its report.
  let directory = scratch;
  if (selected === "libgdx" && output) {
    fs.mkdirSync(path.dirname(output), { recursive: true });
    directory = fs.mkdtempSync(`${output}.evidence-`);
  }
  const report = path.join(directory, "libgdx.json");
  requireCommand(
    "python3",
    [path.join(here, "libgdx/run.py"), "--suite", "--output", report],
    root,
    // Both clients and the language controls build and run each target serially.
    4 * 60 * 60 * 1000
  );
  return JSON.parse(fs.readFileSync(report, "utf8")) as {
    inventory: Inventory;
    results: Result[];
    replay: { ticks: number; checkpoints: number; mismatches: unknown[] };
  };
}

function inventory(suite: string, generated?: Inventory): Inventory {
  const value =
    generated ??
    JSON.parse(fs.readFileSync(path.join(here, suite, "inventory.json"), "utf8"));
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
  const output = path.join(scratch, `${suite}-${source}.probe`);
  requireCommand(path.join(root, "tests/standalone-cc"), [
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
    "src/ui/css/effect.c",
    "src/ui/css/logical.c",
    "src/ui/css/color.c",
    "src/ui/css/supports.c",
    "src/ui/css/gradient.c",
    "src/ui/css/grid.c",
    "src/ui/css/grid_values.c",
    "src/ui/css/tree_selectors.c",
    "src/ui/css/border.c",
    "src/ui/css/corner.c",
    "src/ui/css/background.c",
    "src/ui/css/font.c",
    "src/ui/css/outline.c",
    "src/ui/css/shadow_values.c",
    "src/ui/css/text_decoration.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c",
    "src/ui/css/declarations.c",
    "src/ui/css/typography.c",
    "src/ui/css/shadows.c",
    "src/ui/css/media.c",
    "src/ui/css/motion.c",
    "src/ui/css/motion_spec.c",
    "src/ui/css/motion_values.c"
  ]);
  const results: Result[] = [
    ...cssCases,
    ...numericStyleCases,
    ...syntaxStyleCases,
    ...grammarCases,
    ...logicalCases,
    ...colorStyleCases,
    ...supportsCases,
    ...boxCases,
    ...gradientStyleCases,
    ...gridStyleCases,
    ...treeSelectorCases,
    ...borderCases,
    ...fontCases,
    ...decorationCases,
    ...computedGrammarCases,
    ...backgroundCases,
    ...cornerCases
  ].map(([id, feature, text, expected, mode, inlineStyle]) => {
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
  const numericProbe = nativeProbe("css", "numeric.c", [
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of numericCases) {
    const result = command(numericProbe, [test.text]);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        test.value === undefined
          ? actual.valid === false
          : actual.valid === true &&
            actual.unit === test.unit &&
            Math.abs(actual.value - test.value) <=
              1e-9 * Math.max(1, Math.abs(test.value));
      if (!pass) {
        detail = `expected ${JSON.stringify(test)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const motionProbe = nativeProbe("css", "motion.c", [
    "src/ui/css/declarations.c",
    "src/ui/css/motion.c",
    "src/ui/css/motion_spec.c",
    "src/ui/css/motion_values.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of motionCases) {
    const result = command(motionProbe, test.args);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass = Object.entries(test.expected).every(([key, value]) =>
        typeof value === "number"
          ? typeof actual[key] === "number" &&
            Math.abs(actual[key] - value) <= 1e-6 * Math.max(1, Math.abs(value))
          : actual[key] === value
      );
      if (!pass) {
        detail = `expected ${JSON.stringify(test.expected)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const colorProbe = nativeProbe("css", "color.c", [
    "src/ui/css/color.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of colorCases) {
    const result = command(colorProbe, [test.text]);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        test.rgb === undefined
          ? actual.accepted === false
          : actual.accepted === true &&
            actual.alpha === test.alpha &&
            test.rgb.every((value, index) => Math.abs(actual.rgb[index] - value) <= 1);
      if (!pass) {
        detail = `expected ${JSON.stringify(test)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const gridProbe = nativeProbe("css", "grid.c", [
    "src/ui/css/grid.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of gridCases) {
    const result = command(gridProbe, [
      test.text,
      String(test.available ?? 300),
      String(test.gap ?? 0),
      (test.min ?? []).join(","),
      (test.max ?? []).join(",")
    ]);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        test.sizes === undefined
          ? actual.valid === false && actual.unchanged === true
          : actual.valid === true &&
            actual.sizes.length === test.sizes.length &&
            test.sizes.every(
              (value, index) => Math.abs(value - actual.sizes[index]) <= 1e-6
            );
      if (!pass) {
        detail = `expected ${JSON.stringify(test)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const gridPlacementProbe = nativeProbe("css", "grid_place.c", [
    "src/ui/css/grid.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of gridPlacementCases) {
    const result = command(gridPlacementProbe, [
      String(test.columns),
      String(test.rows),
      String(test.flow),
      ...test.lines.flat()
    ]);
    let pass = false,
      detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        test.items === undefined
          ? actual.valid === false && actual.unchanged === true
          : actual.valid === true &&
            JSON.stringify(actual.items) === JSON.stringify(test.items) &&
            JSON.stringify([actual.columns, actual.rows]) ===
              JSON.stringify(test.extent);
      if (!pass) {
        detail = `expected ${JSON.stringify(test)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: "properties/grid-auto-flow",
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const gradientProbe = nativeProbe("css", "gradient.c", [
    "src/ui/css/gradient.c",
    "src/ui/css/color.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c"
  ]);
  for (const test of gradientCases) {
    const result = command(gradientProbe, [
      test.text,
      ...(test.size ?? [100, 100]).map(String),
      ...(test.point ?? [50, 50]).map(String)
    ]);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        test.rgb === undefined
          ? actual.valid === false && actual.unchanged === true
          : actual.valid === true &&
            Math.abs(actual.alpha - (test.alpha ?? 255)) <= 1 &&
            test.rgb.every((value, index) => Math.abs(actual.rgb[index] - value) <= 1);
      if (!pass) {
        detail = `expected ${JSON.stringify(test)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  const syntaxProbe = nativeProbe("css", "syntax.c", ["src/ui/css/syntax.c"]);
  for (const test of syntaxCases) {
    const result = command(syntaxProbe, [test.text]);
    let pass = false;
    let detail = result.stderr.trim();
    if (result.ok) {
      const actual = JSON.parse(result.stdout);
      pass =
        actual.length === test.expected.length &&
        test.expected.every((expected, index) =>
          Object.entries(expected).every(([key, value]) =>
            isDeepStrictEqual(actual[index][key], value)
          )
        );
      if (!pass) {
        detail = `expected ${JSON.stringify(test.expected)}, observed ${result.stdout.trim()}`;
      }
    }
    results.push({
      id: test.id,
      feature: test.feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  return results;
}

async function html(): Promise<Result[]> {
  const frozen = freezeCompiler(
    "html",
    root,
    scratch,
    (name, args) => requireCommand(name, args, root, 180000),
    () => ({
      input_probe: nativeProbe("html", "input.c", [
        "src/ui/text_input.c",
        "src/ui/range_values.c",
        "src/ui/gauge.c",
        "src/ui/tree.c",
        // Retain only the tree operations used by the headless input probe.
        // The paint commands depend on the graphical host's error handler.
        "-ffunction-sections",
        "-Wl,--gc-sections"
      ]),
      markup_probe: nativeProbe("html", "markup.c", [
        "src/ui/html/document.c",
        "src/ui/html/reflection.c",
        "modules/text/html/warnings.c",
        "src/ui/html/storage.c",
        "src/ui/html/tokenizer.c",
        "src/ui/html/references.c"
      ])
    })
  );
  const {
    compiler,
    runner,
    input_probe: probe,
    markup_probe: markupProbe
  } = frozen.files;
  const results: Result[] = htmlCases.map(({ id, feature }) => {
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
  for (const { id, feature, input, expected } of htmlDocuments) {
    let pass = false;
    let detail = "";
    try {
      const result = command(compiler, ["inspect-html", "-"], root, 60000, input);
      detail = result.stderr.trim();
      if (result.ok) {
        pass = isDeepStrictEqual(JSON.parse(result.stdout), expected);
        if (!pass) {
          detail = `expected ${JSON.stringify(expected)}, observed ${result.stdout.trim()}`;
        }
      }
    } catch (error) {
      detail = String(error);
    }
    results.push({
      id,
      feature,
      status: pass ? "pass" : "fail",
      ...(!pass ? { detail } : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  for (const {
    id,
    feature,
    input,
    expected,
    context,
    formAncestor,
    document,
    warnings,
    property
  } of htmlMarkup) {
    const observed = command(
      markupProbe,
      warnings
        ? ["warnings", context]
        : property
          ? ["reflect", context, property]
          : [
              document ? "document" : "fragment",
              context,
              ...(formAncestor ? ["form"] : [])
            ],
      root,
      60000,
      input
    );
    const pass = observed.ok && observed.stdout === expected;
    results.push({
      id,
      feature,
      status: pass ? "pass" : "fail",
      ...(!pass
        ? {
            detail:
              observed.stderr ||
              `expected ${JSON.stringify(expected)}, observed ${JSON.stringify(observed.stdout)}`
          }
        : {}),
      backends: { native: pass ? "pass" : "fail" }
    });
  }
  // An unsupported API must fail its own program without masking other cases.
  // Check the launcher independently so a broken build is a runner error.
  const source = path.join(scratch, "html-api.ts");
  const writeProgram = (body: string) =>
    fs.writeFileSync(
      source,
      `import { print } from "ziran";\nexport function main() {\n${body}\n}\n`
    );
  const image = path.join(scratch, "html-api.zx");
  const networkScript = path.join(here, "html", "network.sh");
  const userInput = path.join(scratch, "html-input");
  function execute(network = false, input = "") {
    const compiled = command(compiler, ["source", source, "-o", image]);
    if (!compiled.ok) {
      return compiled;
    }
    fs.writeFileSync(userInput, input);
    // The interface exists only in a namespace of this one program.
    return network
      ? command("unshare", ["-rn", "sh", networkScript, runner, image])
      : command(runner, [image], root, 60000, "", {
          ...env,
          ZIRAN_HTML_INPUT: input && userInput
        });
  }
  writeProgram('print("html-api-ready");');
  const ready = execute();
  if (!ready.ok || ready.stdout.trim() !== "html-api-ready") {
    throw Error("Cannot run HTML API probes through the native Ziran runtime");
  }
  const server = new Worker(new URL("./html/responses.ts", import.meta.url));
  try {
    const [origin] = await once(server, "message");
    for (const { features, body, expected, host, input } of htmlPrograms) {
      writeProgram(body.replaceAll("http://127.0.0.1:0", origin));
      const observed = execute(host === "network", input);
      const actual = observed.stdout.replace(/\r?\n$/, "");
      const pass = observed.ok && actual === expected;
      const diagnostic = observed.stderr.replaceAll(source, "<html-api.ts>").trim();
      for (const feature of features) {
        results.push({
          id: `api-${feature}`,
          feature,
          status: pass ? "pass" : "fail",
          ...(!pass
            ? {
                detail: `Expected ${JSON.stringify(expected)}, observed ${diagnostic || JSON.stringify(actual)}. Program: ${body.trim()}`
              }
            : {}),
          backends: { native: pass ? "pass" : "fail" }
        });
      }
    }
  } finally {
    await server.terminate();
  }
  return Object.assign(results, {
    measurement: frozen.finish([
      ...htmlCases.map(({ id }) => JSON.stringify([id, true])),
      ...[...htmlDocuments, ...htmlMarkup, ...htmlPrograms].map((row) =>
        JSON.stringify(row.expected)
      )
    ])
  });
}

async function typescript(reference: Inventory): Promise<Result[]> {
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
  // Capture the inputs before the checker emits fixtures and Chromium runs
  // the reference batches. A change to those sources must invalidate this run.
  fs.mkdirSync(directory);
  const probes = tsSuite(only);
  const build = (name: string, argv: string[]) =>
    requireCommand(
      name,
      argv,
      root,
      name === "make" || (name === "sh" && argv[1] === "make") ? 600000 : 60000
    );
  // Type-only selections never execute a program. Avoid tying their build to
  // native providers, a browser or the portable web engine. A complete run
  // always needs the runner for the console cases.
  const tools =
    only && !probes.programs.length
      ? freezeCompiler("typescript", root, directory, build)
      : freeze("typescript", root, directory, build, {
          webTransport: probes.programs.some(usesWebTransport)
        });
  const { compiler, finish, sourceRoot, sealTypeScript } = tools;
  const { conformance } = await import("./typescript/conformance.ts");
  let execution: Parameters<typeof runProfiles>[0] | undefined;
  let browserReference: string | undefined;
  if ("runner" in tools) {
    const engine = freezeWebEngine(root, directory, compiler, (name, argv) =>
      requireCommand(name, argv, root, 600000)
    );
    const reader = freezeImageReader(root, directory, requireCommand);
    const program = freezeApiWorker(root, directory);
    // Each reference batch starts a fresh Node process. It must also see the
    // same browser harness and loopback server throughout reference generation.
    browserReference = path.join(directory, "browser-reference.mjs");
    const playwright = fileURLToPath(import.meta.resolve("playwright-core"));
    buildSync({
      entryPoints: [path.join(here, "typescript/browser.ts")],
      bundle: true,
      format: "esm",
      platform: "node",
      target: "node22",
      alias: { "playwright-core": playwright },
      external: [playwright],
      outfile: browserReference
    });
    tools.addArtifacts({
      browser_reference: browserReference,
      api_worker: program,
      image_reader: reader,
      web_worker: engine.worker,
      web_module: engine.module,
      web_wasm: engine.wasm
    });
    execution = {
      root,
      directory,
      compiler,
      runner: tools.runner,
      worker: tools.worker,
      engine,
      reader,
      program
    };
  }
  const executionEnv = { ...env, ZIRAN_ROOT: sourceRoot };
  if (!loadedDrivers) {
    throw Error("Missing startup TypeScript driver capture");
  }
  const library = sealTypeScript(loadedDrivers, () =>
    prepareProfiles(
      directory,
      env,
      referenceEngine("node", requireCommand),
      version,
      probes,
      "TypeScript",
      browserReference
    )
  );
  const { expected } = library;
  const results: Result[] = [];
  const describe = (error: unknown) =>
    String(error)
      .replaceAll(directory + "/", "")
      .replaceAll(root + "/", "")
      .replace(/[ \t]+\n/g, "\n")
      .trim()
      .slice(0, 700);
  if (execution) {
    results.push(...(await runProfiles(execution, executionEnv, probes, library)));
  }
  function check(filename: string) {
    const result = command(
      compiler,
      ["check", path.join(directory, filename)],
      root,
      60000,
      "",
      executionEnv
    );
    return result.ok
      ? ""
      : describe(result.stderr || result.stdout || "compiler failed");
  }
  for (const { id, feature, diagnostic, tsx } of probes.rejections) {
    const observed = check(id + (tsx ? ".tsx" : ".ts"));
    const pass = observed.includes(diagnostic + ":");
    results.push({
      id,
      feature,
      status: pass ? "pass" : "fail",
      backends: { reference: "reject", ziran: pass ? "reject" : "fail" },
      ...(!pass
        ? {
            detail: `Expected rejection ${diagnostic}, observed ${observed || "accepted"}`
          }
        : {})
    });
  }
  for (const { id, feature } of probes.contracts) {
    const valid = check(id + ".ts");
    const invalid = check(id + "-invalid.ts");
    const pass = !valid && invalid.includes("TS2322:");
    results.push({
      id,
      feature,
      status: pass ? "pass" : "fail",
      backends: { reference: "pass", ziran: pass ? "pass" : "fail" },
      ...(!pass
        ? {
            detail: valid
              ? `Valid usage rejected: ${valid}`
              : `Expected TS2322, observed ${invalid || "accepted"}`
          }
        : {})
    });
  }
  if (!only) {
    if (!execution) {
      throw Error("Missing TypeScript console runner");
    }
    results.push(
      ...consoleCases("ts", directory, env, compiler, execution.runner, sourceRoot)
    );
  }
  const upstream =
    probes.upstream?.length === 0
      ? []
      : conformance(
          directory,
          compiler,
          reference.sources[1].sha256,
          new Set(
            reference.features
              .filter((f) => f.category === "Conformance files")
              .map((f) => f.id)
          ),
          sourceRoot,
          probes.upstream
        );
  results.push(...upstream);
  const observations = [
    ...probes.programs.map(({ id }) => {
      const output = expected[id];
      return typeof output === "string"
        ? [id, output]
        : [id, "node", output.node, "chromium-secure", output.chromium];
    }),
    ...probes.rejections.map(({ id, diagnostic }) => [id, diagnostic]),
    ...probes.contracts.map(({ id }) => [id, "accept", "TS2322"]),
    ...upstream.map(({ id, expected }) => [id, expected])
  ];
  return Object.assign(results, { measurement: finish(observations) });
}

type Outcome = { ok: boolean; stdout: string; stderr: string };

async function luaBackend(
  observe: () => Outcome | Promise<Outcome>,
  expected: Outcome
) {
  let observed: Outcome;
  try {
    observed = await observe();
  } catch (error) {
    observed = { ok: false, stdout: "", stderr: String(error) };
  }
  if (observed.ok === expected.ok && observed.stdout === expected.stdout) {
    return { status: "pass" };
  }
  const want = expected.stdout.split("\n");
  const got = observed.stdout.split("\n");
  const line = want.findIndex((text, index) => got[index] !== text);
  return {
    status: "fail",
    detail:
      line >= 0 && observed.ok
        ? `line ${line + 1}: expected ${JSON.stringify(want[line])}, observed ${JSON.stringify(got[line] ?? "")}`
        : `exit ${observed.ok ? "success" : "failure"}: ${observed.stderr.trim().split("\n")[0]}`
  };
}

type WebEnvironment = {
  createModule: Parameters<typeof prepareNatives>[0];
  prepareNatives: typeof prepareNatives;
};

// The engine that the web build of an image has.
async function webModule(
  image: string,
  compiler: string
): Promise<WebEnvironment["createModule"]> {
  const output = image.replace(/\.zx$/, "-web");
  requireCommand(
    compiler,
    ["build", image, "--target", "web", "-o", output],
    root,
    600000
  );
  return (await import(pathToFileURL(output + "-native-module.mjs").href)).default;
}

/* Lua cases share a production C/Wasm module. Each case starts a new instance
   with its own image and filesystem. With ZIRAN_COVERAGE_CUT=1 each has the module of
   its own web build, which holds only what the case needs. */
async function webEnvironment(
  directory: string,
  compiler: string
): Promise<WebEnvironment> {
  // Reach io, os and coroutines so the shared web module carries their host natives
  // and stack switching. A program that opens others gets every part of the engine.
  fs.writeFileSync(
    path.join(directory, "standard.lua"),
    'assert(type(loadstring) == "function") print("ok", io ~= nil, os ~= nil, coroutine.running())\n'
  );
  const source = path.join(directory, "web-bootstrap.ts");
  fs.writeFileSync(
    source,
    'import "./standard.lua";\nimport { service } from "ziran";\nservice("apps");\n'
  );
  const image = path.join(directory, "web-bootstrap.zx");
  requireCommand(compiler, ["source", source, "-o", image]);
  // The production bridge contains const enums. Use the web packager's pinned
  // bundler so Node's strip-only TS loader does not have to interpret them.
  const bridge = path.join(directory, "web-bridge.mjs");
  buildSync({
    entryPoints: [path.join(root, "src/platform/web/native.ts")],
    bundle: true,
    format: "esm",
    outfile: bridge
  });
  const { prepareNatives } = await import(pathToFileURL(bridge).href);
  return {
    createModule: await webModule(image, compiler),
    prepareNatives
  };
}

async function webRun(
  environment: WebEnvironment,
  image: Buffer,
  cwd: string,
  variables?: Record<string, string>
): Promise<Outcome> {
  const chunks: string[] = [];
  let timer: NodeJS.Timeout | undefined;
  let natives: Awaited<ReturnType<typeof prepareNatives>> | undefined;
  try {
    const runtime = new Runtime(decode(image), {
      write: (text, kind) => chunks.push(kind === "line" ? text + "\n" : text)
    });
    natives = await environment.prepareNatives(
      environment.createModule,
      () => runtime,
      image,
      (command, capture, input) => {
        const result = spawnSync("/bin/sh", ["-c", command], {
          cwd,
          env: { ...env, ...variables },
          input,
          timeout: 60000,
          maxBuffer: 4 * 1024 * 1024
        });
        if (result.error) {
          return { status: -1 };
        }
        const status = result.signal
          ? os.constants.signals[result.signal]
          : (result.status ?? 0) << 8;
        if (capture) {
          return { status, output: result.stdout };
        }
        chunks.push(result.stdout.toString("utf8"));
        return { status };
      },
      variables
    );
    runtime.native = natives.native;
    await Promise.race([
      natives.start(),
      new Promise<never>((_, reject) => {
        timer = setTimeout(() => reject(Error("browser runtime timed out")), 60000);
      })
    ]);
    return { ok: true, stdout: chunks.join(""), stderr: "" };
  } catch (error) {
    // Emscripten ends an explicit C exit by throwing its exit status.
    if (
      typeof error === "object" &&
      error !== null &&
      "name" in error &&
      error.name === "ExitStatus" &&
      "status" in error &&
      typeof error.status === "number"
    ) {
      return {
        ok: error.status === 0,
        stdout: chunks.join(""),
        stderr: error.status === 0 ? "" : `process exited with status ${error.status}`
      };
    }
    return { ok: false, stdout: chunks.join(""), stderr: String(error) };
  } finally {
    clearTimeout(timer);
    natives?.dispose();
  }
}

async function lua(reference: Inventory): Promise<Result[]> {
  const interpreter = reference.sources.find((source) =>
    source.url.includes("/ftp/lua-")
  );
  if (!interpreter) {
    throw Error("The Lua inventory does not pin the oracle interpreter");
  }
  const oracle = await luaOracle(interpreter);
  const directory = path.join(scratch, "lua");
  fs.mkdirSync(directory);
  const measurement = luaMeasurement(directory, oracle, (name, args) =>
    requireCommand(name, args, root, 600000)
  );
  const { compiler, runner } = measurement;
  // A missing tool or failed web build is a runner error, not a Lua failure.
  const environment = await webEnvironment(directory, compiler);
  await prepareHost(directory);
  measurement.ready();
  const probe = path.join(directory, "standard.zx");
  requireCommand(compiler, [
    "source",
    path.join(directory, "standard.lua"),
    "-o",
    probe
  ]);
  requireCommand(runner, [probe], directory);
  const outputs: string[][] = [];
  const results: Result[] = [];
  const prepared: {
    result: Result;
    bytes: Buffer;
    image: string;
    directory: string;
    expected: Outcome;
    environment: NodeJS.ProcessEnv;
    variables?: Record<string, string>;
  }[] = [];
  const covered = new Set(luaCases.map((test) => test.feature));
  const missing = reference.features.filter((feature) => !covered.has(feature.id));
  if (missing.length) {
    throw Error(
      `Missing Lua probes: ${missing.map((feature) => feature.id).join(", ")}`
    );
  }
  const luaSelected = only ? luaCases.filter(({ id }) => only.includes(id)) : luaCases;
  if (!luaSelected.length) {
    throw Error(`No Lua case matches ${only!.join(", ")}`);
  }
  const extensions = new Set(
    reference.features.filter((f) => f.category === "LuaJIT").map((f) => f.id)
  );
  for (const { id, feature, source, environment: variables } of luaSelected) {
    const caseDirectory = path.join(directory, id);
    fs.mkdirSync(caseDirectory);
    const filename = path.join(caseDirectory, id + ".lua");
    fs.writeFileSync(filename, source.replace(/^\n/, "") + "\n");
    const caseEnvironment = { ...env, ...variables };
    const expected = command(
      extensions.has(feature) ? "python3" : oracle,
      extensions.has(feature)
        ? [path.join(here, "lua/luajit.py"), id + ".lua"]
        : [id + ".lua"],
      caseDirectory,
      60000,
      "",
      caseEnvironment
    );
    if (!expected.ok) {
      throw Error(`Invalid oracle case ${id}: ${expected.stderr}`);
    }
    outputs.push([id, expected.stdout]);
    const result: Result = { id, feature, status: "fail", backends: {} };
    const image = path.join(caseDirectory, id + ".zx");
    let bytes: Buffer;
    try {
      requireCommand(compiler, ["source", filename, "-o", image]);
      bytes = fs.readFileSync(image);
    } catch (error) {
      result.backends = { compile: "fail" };
      result.detail = String(error)
        .replaceAll(directory + "/", "")
        .trim();
      results.push(result);
      continue;
    }

    results.push(result);
    prepared.push({
      result,
      bytes,
      image,
      directory: caseDirectory,
      expected,
      environment: caseEnvironment,
      variables
    });
  }
  const binary = luaNativeBatch(
    prepared.map((test) => test.image),
    directory,
    "-O2",
    compiler,
    directory
  );
  measurement.linked(binary);
  for (const [index, test] of prepared.entries()) {
    const {
      result,
      bytes,
      image,
      expected,
      environment: caseEnvironment,
      variables
    } = test;
    const checks = {
      zx: () => command(runner, [image], test.directory, 60000, "", caseEnvironment),
      native: () =>
        command(binary, [String(index)], test.directory, 60000, "", caseEnvironment),
      portable: async () =>
        webRun(
          process.env.ZIRAN_COVERAGE_CUT === "1"
            ? { ...environment, createModule: await webModule(image, compiler) }
            : environment,
          bytes,
          test.directory,
          variables
        )
    };
    const details: string[] = [];
    for (const [backend, observe] of Object.entries(checks)) {
      const outcome = await luaBackend(observe, expected);
      result.backends![backend] = outcome.status;
      if (outcome.detail) {
        details.push(`${backend}: ${outcome.detail}`);
      }
    }
    result.status = details.length ? "fail" : "pass";
    if (details.length) {
      result.detail = details.join("; ").replaceAll(directory + "/", "");
    }
  }
  return Object.assign(results, { measurement: measurement.finish(outputs) });
}

function rootCommit() {
  return requireCommand("git", ["rev-parse", "HEAD"]).trim();
}

// A published report names a commit, so the measured sources must match it.
function requirePublishableTree(commit: string) {
  const changed = requireCommand("git", [
    "status",
    "--porcelain",
    "--untracked-files=normal",
    "--ignore-submodules=none",
    "--",
    "src",
    "modules",
    "tools",
    "scripts",
    "tests/coverage",
    "ziran",
    "Makefile",
    "package.json",
    "package-lock.json"
  ]).trim();
  if (changed) {
    throw Error(`Measured sources differ from ${commit}:\n${changed}`);
  }
  if (!command("git", ["merge-base", "--is-ancestor", commit, "origin/master"]).ok) {
    throw Error(`Push ${commit} to origin/master before publishing its coverage`);
  }
}

const commit = rootCommit();
if (selected === "publish") {
  if (only) {
    throw Error("Cannot publish a filtered run");
  }
  requirePublishableTree(commit);
}
try {
  const suites = [];
  const runners: Record<
    string,
    (reference: Inventory) => Result[] | Promise<Result[]>
  > = {
    html,
    css,
    tcpip: () =>
      transport(requireCommand("./ziran", ["run", "tests/coverage/tcpip/probe.ts"])),
    ip: () => ip(root, scratch, env),
    glsl: () => shaders("glsl"),
    wgsl: () => shaders("wgsl"),
    json: () => json(root, scratch, env),
    xml: () => xml(root, scratch, env),
    typescript,
    javascript: (reference) =>
      javascript(reference, scratch, env, javascriptLimit, javascriptSeed, only),
    lua,
    c,
    python: () => python(root, scratch, env, only),
    java: () => java(root, scratch, env),
    go: () => go(root, scratch, env),
    "go-stdlib": () => goStdlib(root, scratch, env),
    kotlin: () => kotlin(root, scratch, env),
    pascalscript: () => pascalscript(root, scratch, env, only),
    raylib: () => raylib(root, scratch, env),
    raygui: () => raylib(root, scratch, env, "raygui"),
    direct2d: () => direct2d(root, scratch, env),
    love,
    three: (reference) => three(reference, scratch, env),
    marked: async (reference) => {
      const { marked } = await import("./marked/run.ts");
      return marked(reference, scratch, env);
    },
    xterm: async (reference) => {
      const { xterm } = await import("./xterm/run.ts");
      return xterm(reference, scratch, env);
    },
    cui: (reference) => cui(reference, scratch, env),
    react: (reference) => components(reference, scratch, env),
    "react-native": async (reference) => {
      const { reactNative } = await import("./react-native/run.ts");
      return reactNative(reference, env);
    },
    mui: (reference) => components(reference, scratch, env),
    "x-charts": (reference) => components(reference, scratch, env),
    ...Object.fromEntries(
      pyLibSuites.map((lib) => [
        lib,
        (reference: Inventory) => runPyLibSuite(lib, reference, root, scratch, env)
      ])
    )
  };
  const requested =
    selected === "ui"
      ? uiSuites()
      : selected === "formats"
        ? formatSuites
        : selected === "documents"
          ? documentSuites
          : suiteNames.includes(selected)
            ? [selected]
            : suiteNames;
  for (const name of requested) {
    if (formatSuites.includes(name) && !formatInventoryOnly) {
      const reportPath = path.join(scratch, `${name}.json`);
      requireCommand(
        "python3",
        [
          path.join(here, readerRunners[name] ?? "standards/formats.py"),
          "--suites",
          name,
          "--output",
          reportPath
        ],
        root,
        1200000
      );
      const generated = JSON.parse(fs.readFileSync(reportPath, "utf8"));
      const entry = generated[name];
      const reference = inventory(name);
      const features: Feature[] = entry.suite.features;
      if (
        entry.suite.name !== name ||
        features.length !== reference.features.length ||
        features.some((f, i) => f.id !== reference.features[i].id)
      ) {
        throw Error(`${name}: measured inventory does not match the pinned features`);
      }
      suites.push({ ...entry.suite, measurement: entry.measurement });
      continue;
    }
    const comparison = name === "libgdx" ? libgdx() : undefined;
    const reference = inventory(name, comparison?.inventory);
    const results = (
      formatInventoryOnly
        ? []
        : comparison
          ? comparison.results
          : await runners[name](reference)
    ) as Result[] & {
      measurement?: unknown;
    };
    const ids = new Set(reference.features.map((feature) => feature.id));
    const byFeature = new Map<string, Result[]>();
    const caseIds = new Set<string>();
    for (const result of results) {
      if (!result.id || caseIds.has(result.id)) {
        throw Error(`Empty or duplicate ${name} case ID: ${result.id}`);
      }
      caseIds.add(result.id);
      const group = byFeature.get(result.feature) ?? [];
      group.push(result);
      byFeature.set(result.feature, group);
      if (!ids.has(result.feature)) {
        throw Error(`Case ${result.id} refers to absent feature ${result.feature}`);
      }
    }
    const features = reference.features.map((feature) => {
      const cases = byFeature.get(feature.id) ?? [];
      return {
        ...feature,
        status: featureStatus(name, feature.id, cases),
        cases: cases.map((result) => result.id)
      };
    });
    const categories = categoryCounts(features);
    let recognition: object | undefined;
    if (name === "css") {
      const body = ["values.c", "typography.c", "logical.c"]
        .map((name) => fs.readFileSync(path.join(root, "src/ui/css", name), "utf8"))
        .join("\n");
      const names = new Set(
        [...body.matchAll(/strcasecmp\(\s*p\s*,\s*"([^"]+)"\s*\)/g)].map(
          (match) => match[1]
        )
      );
      for (const match of body.matchAll(/\{\s*"([a-z-]+)"\s*,\s*LOGICAL_/g)) {
        names.add(match[1]);
      }
      const motion = fs.readFileSync(
        path.join(root, "src/ui/css/motion_spec.c"),
        "utf8"
      );
      const motionNames =
        motion.match(/names\[MOTION_FIELDS\]\s*=\s*\{([^}]+)\}/s)?.[1] ?? "";
      for (const match of motionNames.matchAll(/"([^"]+)"/g)) {
        names.add(match[1]);
      }
      for (const match of motion.matchAll(
        /strcasecmp\(\s*name\s*,\s*"([^"]+)"\s*\)/g
      )) {
        names.add(match[1]);
      }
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
    const unresolved = results.filter(
      (result) => result.status === "unresolved"
    ).length;
    const tested = features.filter((feature) => feature.status !== "untested").length;
    const backends = backendCounts(results);
    suites.push({
      name,
      inventory_version: reference.sources[0].version,
      ...(comparison ? { replay: comparison.replay } : {}),
      sources: reference.sources,
      excluded: reference.excluded,
      ...(results.measurement ? { measurement: results.measurement } : {}),
      ...(name === "javascript"
        ? {
            sampling: {
              seed: javascriptSeed,
              limit: javascriptLimit,
              selected: results.filter((r) => r.feature.startsWith("test/")).length,
              eligible: features.filter(
                (f) => f.id.startsWith("test/") && f.category !== "Outside adapter"
              ).length,
              excluded_files: reference.excluded.reduce(
                (sum, item) => sum + (item.count ?? 0),
                0
              ),
              metric:
                "Test262 behavior and syntax checks within the full file and API inventory"
            }
          }
        : {}),
      summary: {
        features: features.length,
        tested_features: tested,
        untested_features: features.length - tested,
        tested_feature_percent: percent(tested, features.length),
        cases: results.length,
        passed,
        failed: results.length - passed - unresolved,
        ...(unresolved ? { unresolved } : {}),
        case_pass_percent: percent(passed, results.length),
        inventory_complete: features.every((feature) => feature.status === "pass"),
        backends
      },
      categories,
      recognition,
      results,
      features
    });
  }
  // A single language measurement belongs to the revision captured when
  // its tools were frozen. Other commits can land during process startup.
  // Multi-suite publication still requires the original clean checkout.
  const measuredCommit = ["typescript", "javascript", "go", "go-stdlib"].includes(
    selected
  )
    ? suites[0].measurement.capture.commit
    : commit;
  const report = {
    format: 1,
    standards_conformance: "not established",
    generated_at: new Date().toISOString(),
    commit: measuredCommit,
    suites
  };
  const text = JSON.stringify(report, null, 2) + "\n";
  if (output) {
    fs.mkdirSync(path.dirname(output), { recursive: true });
    fs.writeFileSync(output, text);
  }
  // Unsupported features are a result. A program that never ran is none.
  const problems = formatInventoryOnly
    ? []
    : suites.flatMap((suite) =>
        suite.results.length
          ? silentBackends(suite.results).map((text) => `${suite.name}: ${text}`)
          : [`${suite.name}: NO RESULT: no cases ran`]
      );
  if (selected === "publish") {
    if (problems.length) {
      throw Error(`Nothing published:\n${problems.join("\n")}`);
    }
    if (rootCommit() !== commit) {
      throw Error("Checkout changed during measurement");
    }
    requirePublishableTree(commit);
    const published = await publish(report, text);
    console.log(`Published ${published.report}\nIndex ${published.index}`);
  }
  if (args.includes("--json")) {
    process.stdout.write(text);
  } else {
    for (const suite of suites) {
      const s = suite.summary;
      console.log(
        `${suite.name}: ${s.passed}/${s.cases} behavior cases pass; ${s.failed} fail; ${s.unresolved ?? 0} unresolved; ${s.tested_features}/${s.features} inventory features exercised (${s.tested_feature_percent}%); ${s.untested_features} untested. Full conformance not established.`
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
  for (const problem of problems) {
    console.error(problem);
    process.exitCode = 1;
  }
  const expected = JSON.parse(
    fs.readFileSync(path.join(root, "tests/coverage/expected.json"), "utf8")
  );
  for (const { name, results } of suites) {
    if (formatInventoryOnly) {
      continue;
    }
    const whole =
      !only && !(name === "javascript" && javascriptLimit < expected[name].passes);
    if (!reportExpected(name, results, expected[name], whole)) {
      process.exitCode = 1;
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
