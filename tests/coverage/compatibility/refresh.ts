import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { createRequire } from "node:module";
import ts from "typescript";

const require = createRequire(import.meta.url);
const root = path.resolve(import.meta.dirname, "../../..");
const rn = process.argv[2];
if (!rn) {
  throw Error(
    "Pass the installed react-native package directory from the Android reference build"
  );
}
const entries = [
  ["react-native", rn, "types_generated/index.d.ts", "0.88.1"],
  [
    "react-dom",
    path.join(root, "node_modules/react-dom"),
    "cjs/react-dom.production.js",
    require("../../../package.json").devDependencies["react-dom"]
  ],
  [
    "react-dom/client",
    path.join(root, "node_modules/react-dom"),
    "cjs/react-dom-client.production.js",
    require("../../../package.json").devDependencies["react-dom"]
  ]
];
const inventory = entries.map(([name, dir, file, version]) => {
  if (require(path.resolve(dir, "package.json")).version !== version) {
    throw Error(`Expected ${name} ${version}`);
  }
  const bytes = fs.readFileSync(path.join(dir, file));
  const names: string[] = [];
  if (name === "react-native") {
    const source = ts.createSourceFile(file, bytes.toString(), ts.ScriptTarget.Latest);
    for (const node of source.statements) {
      if (!ts.isExportDeclaration(node) || node.isTypeOnly) {
        continue;
      }
      if (node.exportClause && ts.isNamespaceExport(node.exportClause)) {
        names.push(node.exportClause.name.text);
        continue;
      }
      if (!node.exportClause || !ts.isNamedExports(node.exportClause)) {
        throw Error("Unexpected React Native re-export");
      }
      for (const item of node.exportClause.elements) {
        if (!item.isTypeOnly) {
          names.push(item.name.text);
        }
      }
    }
  } else {
    for (const match of bytes.toString().matchAll(/^exports\.(\w+) =/gm)) {
      names.push(match[1]);
    }
  }
  if (!names.length || names.length !== new Set(names).size) {
    throw Error(`Unexpected ${name} export list`);
  }
  const excluded = names.filter((id) =>
    /^(?:__|unstable_|experimental_|version$)/.test(id)
  );
  return {
    name,
    version,
    file,
    sha256: createHash("sha256").update(bytes).digest("hex"),
    exports: names.filter((id) => !excluded.includes(id)).sort(),
    excluded: excluded.sort()
  };
});
fs.writeFileSync(
  path.join(import.meta.dirname, "exports.json"),
  JSON.stringify(inventory, null, 2) + "\n"
);
