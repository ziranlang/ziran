import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import * as reference from "marked";
import ts from "typescript";

export const version = "18.4.1";
const directory = path.dirname(fileURLToPath(import.meta.resolve("marked")));
const base = `https://cdn.jsdelivr.net/npm/marked@${version}/lib/`;

export const corpus = fs.readFileSync(new URL("commonmark.json", import.meta.url));
const corpusHash = createHash("sha256").update(corpus).digest("hex");

export function inventory() {
  if (
    corpusHash !== "d431b29d97b6f73e69d547109cf5081578fac931e72afe95639ebe766c1b2a20"
  ) {
    throw Error("CommonMark example set changed");
  }
  const pkg = JSON.parse(
    fs.readFileSync(path.resolve(directory, "../package.json"), "utf8")
  );
  if (pkg.version !== version) {
    throw Error(`Marked ${version} is required, found ${pkg.version}`);
  }
  const declarations = fs.readFileSync(path.join(directory, "marked.d.ts"), "utf8");
  const source = ts.createSourceFile(
    "marked.d.ts",
    declarations,
    ts.ScriptTarget.Latest,
    true
  );
  const features = new Map<
    string,
    { id: string; name: string; category: string; url: string }
  >();
  function add(id: string, category: string) {
    features.set(id, { id, name: id, category, url: base + "marked.d.ts" });
  }
  // Start from the complete runtime namespace, including function aliases.
  for (const name of Object.keys(reference)) {
    add(name, "Exports");
  }
  // Every public method, accessor and data field is part of the inventory.
  // A declaration overload describes the same operation as its siblings.
  for (const node of source.statements) {
    if (!ts.isClassDeclaration(node) || !node.name) {
      continue;
    }
    const name = node.name.text.replace(/^_/, "");
    if (!(name in reference)) {
      throw Error(`Unrecognized Marked class ${name}`);
    }
    for (const member of node.members) {
      if (!member.name || !ts.isIdentifier(member.name)) {
        continue;
      }
      const modifiers = ts.canHaveModifiers(member) ? ts.getModifiers(member) : [];
      if (modifiers?.some((m) => m.kind === ts.SyntaxKind.PrivateKeyword)) {
        continue;
      }
      add(`${name}.${member.name.text}`, name);
    }
  }
  for (const key of Object.keys(reference.getDefaults())) {
    add(`options.${key}`, "Options");
  }
  for (const key of Object.keys(reference.marked)) {
    add(`marked.${key}`, "Function properties");
  }
  return {
    $schema: "../inventory.schema.json",
    suite: "marked",
    sources: [
      ...["marked.esm.js", "marked.d.ts"].map((file) => ({
        name: `marked ${file}`,
        version,
        url: base + file,
        sha256: createHash("sha256")
          .update(fs.readFileSync(path.join(directory, file)))
          .digest("hex"),
        license: "MIT"
      })),
      {
        name: "CommonMark Spec examples by John MacFarlane",
        version: "0.31.2",
        url: "https://spec.commonmark.org/0.31.2/spec.json",
        sha256: corpusHash,
        license: "CC-BY-SA-4.0"
      }
    ],
    features: [...features.values()],
    excluded: []
  };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  fs.writeFileSync(
    new URL("inventory.json", import.meta.url),
    JSON.stringify(inventory(), null, 2) + "\n"
  );
}
