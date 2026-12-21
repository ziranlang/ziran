import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { createRequire } from "node:module";
import { execFileSync } from "node:child_process";
import ts from "typescript";

const require = createRequire(import.meta.url);
const rn = process.argv[2];
const files: Record<string, string> = rn
  ? Object.fromEntries(
      fs
        .readdirSync(path.join(rn, "types_generated"), {
          recursive: true,
          encoding: "utf8"
        })
        .filter((key) => key.endsWith(".d.ts"))
        .map((key) => [
          "types_generated/" + key,
          fs.readFileSync(path.join(rn, "types_generated", key), "utf8")
        ])
    )
  : JSON.parse(
      execFileSync("python3", [path.join(import.meta.dirname, "declarations.py")], {
        encoding: "utf8",
        maxBuffer: 16 * 1024 * 1024
      })
    );
const file = "types_generated/index.d.ts";
const digest = (text: string) => createHash("sha256").update(text).digest("hex");
if (
  digest(files[file]) !==
    "34b15149f573c1d032f3049dfce13b9136255783aa77763f8f1a64beaef770d3" ||
  (rn && require(path.resolve(rn, "package.json")).version !== "0.88.1")
) {
  throw Error("Expected React Native 0.88.1");
}
const options = {
  lib: ["lib.esnext.d.ts"],
  types: [],
  moduleResolution: ts.ModuleResolutionKind.Bundler,
  module: ts.ModuleKind.ESNext
};
const host = ts.createCompilerHost(options);
const directory =
  path.resolve(import.meta.dirname, "../../../node_modules/react-native") + "/";
const read = host.readFile;
host.fileExists = (file) =>
  file.startsWith(directory)
    ? Object.hasOwn(files, file.slice(directory.length))
    : ts.sys.fileExists(file);
host.readFile = (file) =>
  file.startsWith(directory) ? files[file.slice(directory.length)] : read(file);
host.directoryExists = (dir) =>
  (dir + "/").startsWith(directory) || ts.sys.directoryExists(dir);
const getSource = host.getSourceFile;
host.getSourceFile = (name, version) =>
  !host.fileExists(name)
    ? undefined
    : name.startsWith(directory)
      ? ts.createSourceFile(name, host.readFile(name)!, version, true)
      : getSource(name, version);
const program = ts.createProgram([directory + file], options, host);
const checker = program.getTypeChecker();
const source = program.getSourceFile(directory + file)!;
const names = new Set<string>();
const members = new Set<string>();
for (const statement of source.statements) {
  if (!ts.isExportDeclaration(statement) || !statement.exportClause) {
    continue;
  }
  const items = ts.isNamespaceExport(statement.exportClause)
    ? [statement.exportClause]
    : statement.exportClause.elements;
  for (const item of items) {
    const name = item.name.text;
    const typeOnly =
      statement.isTypeOnly || (ts.isExportSpecifier(item) && item.isTypeOnly);
    (typeOnly ? members : names).add(name);
    const symbol = checker.getSymbolAtLocation(item.name);
    if (!symbol) {
      throw Error(`Missing declaration for ${name}`);
    }
    const target =
      symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol;
    const type = typeOnly
      ? checker.getDeclaredTypeOfSymbol(target)
      : checker.getTypeOfSymbolAtLocation(target, item.name);
    for (const current of [
      type,
      ...type.getConstructSignatures().map((signature) => signature.getReturnType())
    ]) {
      for (const property of current.getProperties()) {
        if (
          !property.declarations?.some((d) =>
            d.getSourceFile().fileName.startsWith(directory)
          )
        ) {
          continue;
        }
        const key = property.getName();
        if (
          !key.startsWith("_") &&
          key !== "prototype" &&
          !property.declarations?.some(
            (d) =>
              ts.getCombinedModifierFlags(d) &
              (ts.ModifierFlags.Private | ts.ModifierFlags.Protected)
          )
        ) {
          members.add(`${name}.${key}`);
        }
      }
    }
  }
}
for (const name of names) {
  members.delete(name);
}
if (!members.has("Alert.alert") || !members.has("ViewProps.style")) {
  throw Error("Unresolved React Native declarations");
}
const react = require("../react/inventory.json");
const dom = react.sources
  .filter((s: { name: string }) => s.name.startsWith("react-dom "))
  .map((s: { name: string; version: string; sha256: string }) => {
    const file = s.name.split(" ")[1];
    const name = file === "index.js" ? "react-dom" : "react-dom/" + file.split(".")[0];
    const exports = react.features
      .filter((f: { category: string }) => f.category === name)
      .map((f: { name: string }) => f.name.slice(name.length + 1));
    if (!exports.length) {
      throw Error(`Missing React DOM API ${name}`);
    }
    return { name, version: s.version, file, sha256: s.sha256, exports, excluded: [] };
  });
const inventory = [
  {
    name: "react-native",
    version: "0.88.1",
    file,
    sha256: digest(files[file]),
    declarationsSha256: digest(
      JSON.stringify(Object.entries(files).sort(([a], [b]) => (a < b ? -1 : 1)))
    ),
    exports: [...names].sort(),
    members: [...members].sort(),
    excluded: []
  },
  ...dom
];
fs.writeFileSync(
  path.join(import.meta.dirname, "exports.json"),
  JSON.stringify(inventory, null, 2) + "\n"
);
