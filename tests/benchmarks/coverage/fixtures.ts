import fs from "node:fs";
import path from "node:path";
import { luaOracle } from "../../coverage/lua/oracle.ts";
import { cases } from "../../coverage/lua/cases.ts";
import { prepareOracle } from "../../coverage/typescript/oracle.ts";
import { referenceEngine } from "../../coverage/conformance/adapter.ts";

const [, , group, directory] = process.argv;
if (
  group === "datetime" ||
  group === "itertools" ||
  group === "pathlib" ||
  group === "collections" ||
  group === "argparse"
) {
  const drivers = await import("../../coverage/pylibs/run.ts");
  const { SUITE_CASES } = await import("../../coverage/pylibs/cases.ts");
  const { buildJavaDriver } = await import("../../coverage/pylibs/java.ts");
  const { default: ts } = await import("typescript");
  const root = process.cwd();
  const { pyImports, mods, probes } = SUITE_CASES[group];
  const typed = drivers.buildTsDriver(root, mods, probes);
  const java = buildJavaDriver(root, mods, probes);
  const files = {
    "probe.py": drivers.buildPythonDriver(pyImports, probes),
    "probe.ts": typed,
    "probe.js": ts.transpileModule(typed, {
      compilerOptions: { target: ts.ScriptTarget.ESNext, module: ts.ModuleKind.ESNext }
    }).outputText,
    "probe.lua": drivers.buildLuaDriver(directory, root, mods, probes),
    "probe.c": drivers.buildCDriver(root, mods, probes),
    "Main.java": java.source,
    "java_imports.c": java.imports,
    "java.bindings": java.bindings
  };
  for (const [name, body] of Object.entries(files)) {
    fs.writeFileSync(path.join(directory, name), body);
  }
  fs.symlinkSync(
    path.join(root, "tests/coverage/pylibs/java_values.c"),
    path.join(directory, "java_values.c")
  );
  console.log(JSON.stringify({ count: probes.length }));
} else if (group === "lua") {
  const inventory = JSON.parse(
    fs.readFileSync("tests/coverage/lua/inventory.json", "utf8")
  );
  const pin = inventory.sources.find((s) => s.url.includes("/ftp/lua-"));
  const engine = await luaOracle(pin);
  const ids = [];
  for (const { id, source } of cases) {
    if (/^os-(clock|date|difftime|time)$/.test(id)) {
      fs.writeFileSync(path.join(directory, id + ".lua"), source);
      ids.push(id);
    }
  }
  if (ids.length !== 4) {
    throw Error("Missing Lua clock programs");
  }
  console.log(JSON.stringify({ engine, ids, version: pin.version }));
} else {
  const { probes, command, checked } =
    await import("../../coverage/dates/typescript.ts");
  const engine = referenceEngine("node", checked);
  prepareOracle(directory, { ...probes, contracts: [] }, command);
  fs.writeFileSync(
    path.join(directory, "run.js"),
    `globalThis.coverageLines = [];
const fixture = await import("./oracle/" + process.argv[2] + ".js");
await fixture.main();
if (!coverageLines.length) throw Error("Empty output");
console.log(coverageLines.join("\\n"));\n`
  );
  console.log(
    JSON.stringify({
      engine,
      ids: probes.programs.map((p) => p.id),
      version: checked(engine, ["--version"]).trim(),
      contracts: probes.contracts.length
    })
  );
}
