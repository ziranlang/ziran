// Read the public SDK entry points, including generated bindings for C99 entries.
import fs from "node:fs";
import { execFileSync } from "node:child_process";
import { resolve } from "node:path";
import ts from "typescript";

const { entries, pins } = JSON.parse(fs.readFileSync(0, "utf8"));
const paths = Object.values(entries).map((source) => source.replace(/\.c$/, ".d.ts"));
const options = {
  noEmit: true,
  strict: true,
  types: [],
  target: ts.ScriptTarget.ES2022,
  module: ts.ModuleKind.ESNext,
  moduleResolution: ts.ModuleResolutionKind.Bundler,
  jsx: ts.JsxEmit.Preserve,
  allowImportingTsExtensions: true
};
// A module can have work in progress. Document the revisions selected by the SDK.
const sources = new Map(
  paths.map((path) => {
    const root = path.split("/").slice(0, 2).join("/");
    const file = path.slice(root.length + 1);
    const text = execFileSync(
      "git",
      ["-C", root, "show", `${pins[root.split("/")[1]]}:${file}`],
      { encoding: "utf8" }
    );
    return [resolve(path), text];
  })
);
const host = ts.createCompilerHost(options);
const read = host.readFile;
host.readFile = (path) => sources.get(resolve(path)) ?? read(path);
const program = ts.createProgram(paths, options, host);
const checker = program.getTypeChecker();
const flags =
  ts.TypeFormatFlags.NoTruncation |
  ts.TypeFormatFlags.UseAliasDefinedOutsideCurrentScope;
const docs = {};
for (const [i, key] of Object.keys(entries).entries()) {
  const file = program.getSourceFile(paths[i]);
  if (!file || program.getSyntacticDiagnostics(file).length) {
    throw new Error(`Check declarations for ${key}`);
  }
  const values = [];
  for (const symbol of checker.getExportsOfModule(checker.getSymbolAtLocation(file))) {
    const decl = symbol.valueDeclaration;
    if (!decl) {
      continue;
    }
    const type = checker.getTypeOfSymbolAtLocation(symbol, decl);
    const signature = checker.typeToString(type, decl, flags);
    if (signature === "any" || signature.includes('import("/')) {
      throw new Error(`Unresolved export ${key}.${symbol.name}`);
    }
    values.push(`${symbol.name}: ${signature}`);
  }
  if (!values.length) {
    throw new Error(`Missing exports for ${key}`);
  }
  const types = file.statements
    .filter(
      (node) =>
        ts.isTypeAliasDeclaration(node) ||
        ts.isInterfaceDeclaration(node) ||
        (ts.isImportDeclaration(node) && node.importClause?.isTypeOnly)
    )
    .map((node) => node.getText(file));
  docs[key] = { values, types };
}
process.stdout.write(JSON.stringify(docs));
