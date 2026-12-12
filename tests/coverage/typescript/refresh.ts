import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createHash } from "node:crypto";
import ts from "typescript";
import { SyntaxKind } from "typescript-reference/unstable/ast";

const here = path.dirname(fileURLToPath(import.meta.url));
const packageFile = fileURLToPath(
  import.meta.resolve("typescript-reference/package.json")
);
const metadata = JSON.parse(fs.readFileSync(packageFile, "utf8"));
const platformFile = fileURLToPath(
  import.meta.resolve(
    `@typescript/typescript-${process.platform}-${process.arch}/package.json`
  )
);
const platformMetadata = JSON.parse(fs.readFileSync(platformFile, "utf8"));
if (platformMetadata.version !== metadata.version) {
  throw Error("Reference library and checker versions differ");
}
const library = path.join(path.dirname(platformFile), "lib");
const features = new Map<
  string,
  { id: string; category: string; name: string; url: string }
>();
const excluded: object[] = [];
// The 7.0.2 package predates the move from typescript-go into TypeScript/tsc.
// Pin the corresponding release in the canonical repository. All 87 ESNext
// library files have identical Git blob IDs in this release and the package.
if (
  metadata.version !== "7.0.2" ||
  platformMetadata.gitHead !== "2bd066d87f5bafd315be9f40889d0a60b9e58e0b"
) {
  throw Error("Verify the TypeScript release revision before refreshing");
}
const revision = "1e4744d68260a7cb91b62b12edc3f6a2187faaf1";
const source = `https://github.com/microsoft/TypeScript/tree/${revision}/tsc`;
const blob = source.replace("/tree/", "/blob/");
const archive = `https://registry.npmjs.org/typescript/-/typescript-${metadata.version}.tgz`;
for (const [name, value] of Object.entries(SyntaxKind)) {
  if (
    typeof value !== "number" ||
    (value < SyntaxKind.QualifiedName && !name.endsWith("Literal")) ||
    value > SyntaxKind.SourceFile
  ) {
    continue;
  }
  const feature = {
    id: `syntax/${name}`,
    category: "syntax",
    name,
    url: `${blob}/internal/ast/kind_generated.go`
  };
  if (name.startsWith("JSDoc") || /^(First|Last|Count)/.test(name)) {
    continue;
  }
  features.set(feature.id, feature);
}
const files = new Map<string, string>();

function visit(name: string) {
  const filename = `lib.${name}.d.ts`;
  if (files.has(filename)) {
    return;
  }
  const text = fs.readFileSync(path.join(library, filename), "utf8");
  files.set(filename, text);
  for (const match of text.matchAll(/<reference lib="([^"]+)"/g)) {
    visit(match[1]);
  }
  const parsed = ts.createSourceFile(filename, text, ts.ScriptTarget.Latest, true);
  if (
    (parsed as ts.SourceFile & { parseDiagnostics: readonly ts.Diagnostic[] })
      .parseDiagnostics.length
  ) {
    throw Error(`Cannot parse current reference declarations: ${filename}`);
  }
  const add = (name: string, node: ts.Node) => {
    const feature = {
      id: `library/${name}`,
      category: "library",
      name,
      url: `${blob}/internal/bundled/libs/${filename}#L${parsed.getLineAndCharacterOfPosition(node.getStart(parsed)).line + 1}`
    };
    if (ts.getJSDocDeprecatedTag(node)) {
      excluded.push({
        ...feature,
        reason: "Deprecated in current TypeScript declarations"
      });
      return;
    }
    features.set(feature.id, feature);
  };
  function declarations(statements: ts.NodeArray<ts.Statement>, prefix = "") {
    for (const statement of statements) {
      if (ts.isInterfaceDeclaration(statement)) {
        for (const member of statement.members) {
          if (
            member.name &&
            (ts.isIdentifier(member.name) || ts.isStringLiteral(member.name))
          ) {
            add(`${prefix}${statement.name.text}.${member.name.text}`, member);
          }
        }
      } else if (ts.isFunctionDeclaration(statement) && statement.name) {
        add(prefix + statement.name.text, statement);
      } else if (ts.isVariableStatement(statement)) {
        for (const declaration of statement.declarationList.declarations) {
          if (ts.isIdentifier(declaration.name)) {
            add(prefix + declaration.name.text, declaration);
          }
        }
      } else if (
        ts.isModuleDeclaration(statement) &&
        statement.body &&
        ts.isModuleBlock(statement.body)
      ) {
        declarations(statement.body.statements, prefix + statement.name.text + ".");
      }
    }
  }
  declarations(parsed.statements);
}

visit("esnext");
const hash = createHash("sha256");
hash.update(JSON.stringify(SyntaxKind));
for (const [name, text] of [...files].sort(([a], [b]) => a.localeCompare(b))) {
  hash.update(name + "\n" + text);
}
fs.writeFileSync(
  path.join(here, "inventory.json"),
  JSON.stringify(
    {
      $schema: "../inventory.schema.json",
      suite: "typescript",
      sources: [
        {
          name: "TypeScript AST and ESNext standard library",
          version: metadata.version,
          url: archive,
          sha256: hash.digest("hex"),
          license: "Apache-2.0",
          definitions: source
        }
      ],
      features: [...features.values()].sort((a, b) => a.id.localeCompare(b.id)),
      excluded
    },
    null,
    2
  ) + "\n"
);
console.log(
  `typescript ${metadata.version}: ${features.size} AST/library features from ${files.size} current library files`
);
