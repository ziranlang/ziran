import fs from "node:fs";
import path from "node:path";
import { createRequire } from "node:module";
import { execFileSync } from "node:child_process";
import { build } from "esbuild";
import { scenes } from "./layout.ts";
import { yoga } from "./reference/yoga.ts";
import { declared } from "./declared.ts";
import { exported } from "./names.ts";
import { aliases } from "./aliases.ts";
import { unused } from "./platforms.ts";
import { backed, childless, dormant, unfilled, unreachable } from "./idle.ts";

/* Record what React Native itself answers. Its packages are large and only this
 * script needs them, so install them in a folder of their own first. Its layout
 * engine also needs g++:
 *   npm install --ignore-scripts react-native@0.88.1 react@19.3.1 react-test-renderer@19.3.1 \
 *     @react-native/js-polyfills@0.88.1 @react-native/babel-preset@0.88.1 @babel/core@7 babel-plugin-transform-flow-enums
 *   node tests/coverage/react-native/refresh.ts FOLDER
 * Append --js to refresh only JavaScript cases, retaining the recorded Yoga scenes. */
const here = import.meta.dirname;
const packages = path.resolve(process.argv[2] ?? "");
const require = createRequire(path.join(packages, "package.json"));
const entries = JSON.parse(
  fs.readFileSync(path.join(here, "../compatibility/exports.json"), "utf8")
);
const pin = entries.find((entry: any) => entry.name === "react-native");
const { version } = require("react-native/package.json");
if (version !== pin.version) {
  throw Error(`Install react-native ${pin.version}, not ${version}`);
}

const url = (file: string) =>
  `https://cdn.jsdelivr.net/npm/react-native@${version}/${file}`;
const names: string[] = [...pin.exports, ...pin.members];
const declarations = path.join(
  packages,
  "node_modules/react-native/types_generated/index.d.ts"
);
const without = unused(declarations, names);
const row = (id: string) => {
  const owner = id.split(".")[0];
  const category = !pin.exports.includes(owner)
    ? "Declarations"
    : id === owner
      ? "Exports"
      : "Members";
  return { id, name: id, url: url(pin.file), category };
};
const inventory = {
  $schema: "../inventory.schema.json",
  suite: "react-native",
  sources: [
    {
      name: "react-native types",
      version,
      url: url(pin.file),
      sha256: pin.sha256,
      license: "MIT"
    }
  ],
  features: names.filter((id) => !without.has(id)).map(row),
  excluded: [...without].map(([id, reason]) => ({ ...row(id), reason }))
};

const kotlin = path.join(
  path.dirname(require.resolve("react-native/package.json")),
  "ReactAndroid/src/main/java/com/facebook/react"
);
for (const file of new Set(Object.values(childless))) {
  if (
    /ViewGroupManager/.test(fs.readFileSync(path.join(kotlin, "views", file), "utf8"))
  ) {
    throw Error(`${file} takes children after all`);
  }
}
const sources = fs
  .readdirSync(kotlin, { recursive: true, encoding: "utf8" })
  .filter((file) => /\.(kt|java)$/.test(file))
  .map((file) => fs.readFileSync(path.join(kotlin, file), "utf8"));
for (const id of unfilled) {
  if (sources.some((text) => text.includes(`"${id.split(".")[1]}"`))) {
    throw Error(`Android sends ${id} after all`);
  }
}
const typed = path.join(path.dirname(kotlin.split("ReactAndroid")[0]), "react-native");
for (const name of unreachable) {
  const users = fs
    .readdirSync(path.join(typed, "types_generated"), {
      recursive: true,
      encoding: "utf8"
    })
    .filter(
      (file) =>
        file.endsWith(".d.ts") &&
        !/ReactPrivate|ReactFabricPublicInstance|Renderer|react-private/.test(file)
    )
    .filter((file) =>
      fs.readFileSync(path.join(typed, "types_generated", file), "utf8").includes(name)
    );
  if (users.join() !== "index.d.ts") {
    throw Error(`${name} is of use after all: ${users}`);
  }
}
const turning = sources.filter((text) => text.includes('"backfaceVisibility"')).length;
if (turning !== 1 || !fs.existsSync(path.join(kotlin, backed))) {
  throw Error("Another view than the plain one has a back after all");
}
for (const [property, file, says] of dormant) {
  if (!says.test(fs.readFileSync(path.join(kotlin, file), "utf8"))) {
    throw Error(`${property} does something on Android after all`);
  }
}

const babel = require("@babel/core");
const presets = [
  [require.resolve("@react-native/babel-preset"), { enableBabelRuntime: false }]
];
const plugins = [require.resolve("babel-plugin-transform-flow-enums")];
const scratch = fs.mkdtempSync(path.join(packages, "reference-"));
try {
  const bundle = path.join(scratch, "bundle.cjs");
  await build({
    entryPoints: [path.join(here, "reference/entry.ts")],
    outfile: bundle,
    bundle: true,
    platform: "neutral",
    format: "cjs",
    nodePaths: [path.join(packages, "node_modules")],
    alias: { react: path.join(packages, "node_modules/react") },
    mainFields: ["react-native", "main"],
    conditions: ["react-native", "require"],
    resolveExtensions: [".android.js", ".native.js", ".js", ".jsx", ".json", ".ts"],
    define: { __DEV__: "true", "process.env.NODE_ENV": '"development"' },
    loader: { ".png": "dataurl" },
    logLevel: "error",
    plugins: [
      {
        name: "react-native",
        setup(context) {
          const filter = /node_modules\/(react-native|@react-native)\/.*\.js$/;
          context.onLoad({ filter }, async ({ path: filename }) => {
            const { code } = await babel.transformFileAsync(filename, {
              presets,
              plugins,
              babelrc: false,
              configFile: false,
              compact: false
            });
            return { contents: code, loader: "js" };
          });
        }
      }
    ]
  });
  const host = path.join(here, "reference/host.cjs");
  const output = execFileSync(process.execPath, ["-r", host, bundle], {
    encoding: "utf8",
    env: {
      ...process.env,
      RN_FOLDER: path.dirname(require.resolve("react-native/package.json"))
    },
    maxBuffer: 1 << 26,
    timeout: 180000
  });
  const lines = output.split("\n");
  const broken = lines.find((line) => line.startsWith("broken "));
  if (broken) {
    throw Error(broken.slice(7));
  }
  if (!lines.includes("complete")) {
    throw Error("React Native did not finish every case");
  }
  const cases = lines
    .filter((line) => line.startsWith("case "))
    .map((line) => JSON.parse(line.slice(5)));
  const jsOnly = process.argv[3] === "--js";
  if (!jsOnly) {
    cases.push(
      ...yoga(scenes, path.join(packages, "node_modules/react-native"), scratch)
    );
  }
  const failed = cases.filter(([, text]) => text.startsWith("failed: "));
  if (failed.length) {
    throw Error(`Invalid cases:\n${failed.map((item) => item.join(": ")).join("\n")}`);
  }
  const save = (name: string, value: unknown) =>
    fs.writeFileSync(path.join(here, name), JSON.stringify(value, null, 2) + "\n");
  if (jsOnly) {
    const previous = JSON.parse(
      fs.readFileSync(path.join(here, "expected.json"), "utf8")
    );
    if (previous.version !== version) {
      throw Error("Refresh the entire suite after a version change");
    }
    const result = Object.fromEntries(cases);
    for (const scene of scenes) {
      if (typeof previous.cases[scene.id] !== "string") {
        throw Error(`Missing Yoga reference for ${scene.id}`);
      }
      result[scene.id] = previous.cases[scene.id];
    }
    save("expected.json", { version, cases: result });
  } else {
    save("expected.json", { version, cases: Object.fromEntries(cases) });
    save("properties.json", declared(declarations));
    save("names.json", exported(declarations));
  }
  save("inventory.json", inventory);
  const types = inventory.features
    .filter(({ category }) => category === "Declarations")
    .map(({ id }) => id)
    .filter((id, _, all) => !all.some((other) => other.startsWith(`${id}.`)));
  save("aliases.json", aliases(declarations, types));
  console.log(`Recorded ${cases.length} cases from React Native ${version}`);
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
