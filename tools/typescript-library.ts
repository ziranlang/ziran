// Build declaration data for Ziran's C type checker. No compiler or application
// uses TypeScript at runtime. Pass a directory containing the pinned upstream
// tsc/internal/bundled/libs files from https://github.com/microsoft/TypeScript.
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import ts from "typescript";

const revision = "9cb19ed126c7a88004cb64ef52b2ecbf26f56b42";
const digest = "4865d5c16fd07a7848e63dad0ad9c41633934493f675b7f733267917c513d675";
const directory = path.resolve(process.argv[2]);
const files = new Set<string>();

function collect(name: string) {
  const file = `lib.${name}.d.ts`;
  if (files.has(file)) {
    return;
  }
  files.add(file);
  for (const match of fs
    .readFileSync(path.join(directory, file), "utf8")
    .matchAll(/<reference lib="([^"]+)"/g)) {
    collect(match[1]);
  }
}

collect("esnext");
const hash = createHash("sha256");
const paths = [...files].sort().map((name) => {
  const file = path.join(directory, name);
  hash.update(name + "\n").update(fs.readFileSync(file));
  return file;
});
if (hash.digest("hex") !== digest) {
  throw Error(`Expected ESNext at ${revision}`);
}
const program = ts.createProgram(paths, {
  noLib: true,
  strict: true,
  target: ts.ScriptTarget.ESNext
});
const checker = program.getTypeChecker();
const declarations = new Map<string, ts.Type>();
const names = new Map<ts.Type, string>();
const generics = new Set<string>();

function register(name: string, type: ts.Type) {
  declarations.set(name, type);
  if (type.flags & ts.TypeFlags.Object) {
    names.set(type, name);
  }
}

for (const file of program.getSourceFiles()) {
  if (program.getSyntacticDiagnostics(file).length) {
    throw Error(`Unsupported declaration syntax in ${file.fileName}`);
  }
  for (const statement of file.statements) {
    if (
      ts.isModuleDeclaration(statement) &&
      ["Intl", "Temporal"].includes(statement.name.text) &&
      statement.body &&
      ts.isModuleBlock(statement.body)
    ) {
      for (const node of statement.body.statements) {
        if (!ts.isInterfaceDeclaration(node) && !ts.isTypeAliasDeclaration(node)) {
          continue;
        }
        const name = `${statement.name.text}.${node.name.text}`;
        if (node.typeParameters?.length) {
          if (
            !ts.isInterfaceDeclaration(node) ||
            node.typeParameters[0].name.text !== "Units"
          ) {
            continue;
          }
          generics.add(name);
        }
        register(name, checker.getTypeAtLocation(node));
      }
    } else if (
      ts.isInterfaceDeclaration(statement) &&
      ["BigIntToLocaleStringOptions", "Date"].includes(statement.name.text)
    ) {
      register(statement.name.text, checker.getTypeAtLocation(statement));
    }
  }
}

// Resolve merged, inherited, mapped and instantiated properties here. The C
// frontend parses the resulting structural types lazily, within its own arena.
// Exclude unrepresentable signatures (overloads, symbols, template strings)
// instead of weakening them to `any`.
class Unsupported extends Error {}

function render(type: ts.Type): string {
  const flags = type.flags;
  if (
    flags &
    (ts.TypeFlags.Boolean |
      ts.TypeFlags.BooleanLiteral |
      ts.TypeFlags.String |
      ts.TypeFlags.Number |
      ts.TypeFlags.StringLiteral |
      ts.TypeFlags.NumberLiteral |
      ts.TypeFlags.Undefined |
      ts.TypeFlags.Null |
      ts.TypeFlags.Never |
      ts.TypeFlags.Void |
      ts.TypeFlags.BigInt)
  ) {
    return checker.typeToString(type);
  }
  if (type.isUnion()) {
    return [...new Set(type.types.map(render))].join(" | ");
  }
  if (type.isTypeParameter() && type.symbol.name === "Units") {
    return "Units";
  }
  if (
    flags & ts.TypeFlags.IndexedAccess &&
    checker.typeToString(type).endsWith("[Units]")
  ) {
    return "PluralUnits";
  }
  if (names.has(type)) {
    return names.get(type)!;
  }
  if (checker.isArrayType(type)) {
    return `Array<${render(checker.getTypeArguments(type as ts.TypeReference)[0])}>`;
  }
  const calls = type.getCallSignatures();
  // A family of unary overloads with the same return type accepts the union
  // of its argument types. Preserve correlated overloads for future support.
  if (
    calls.length > 1 &&
    calls.every((call) => {
      const parameter = call.parameters[0]?.valueDeclaration;
      return (
        call.parameters.length === 1 &&
        !call.typeParameters &&
        parameter &&
        ts.isParameter(parameter) &&
        !parameter.questionToken &&
        !parameter.dotDotDotToken &&
        call.getReturnType() === calls[0].getReturnType()
      );
    })
  ) {
    const parameters = calls.map((call) =>
      render(checker.getTypeOfSymbol(call.parameters[0]))
    );
    return `(value: ${parameters.join(" | ")}) => ${render(calls[0].getReturnType())}`;
  }
  if (calls.length === 1 && !calls[0].typeParameters) {
    const call = calls[0];
    const args = call.parameters.map((p) => {
      const decl = p.valueDeclaration;
      if (
        !decl ||
        !ts.isParameter(decl) ||
        decl.dotDotDotToken ||
        !ts.isIdentifier(decl.name)
      ) {
        throw new Unsupported();
      }
      return `${p.name}${decl.questionToken ? "?" : ""}: ${render(checker.getTypeOfSymbol(p))}`;
    });
    return `(${args.join(", ")}) => ${render(call.getReturnType())}`;
  }
  if (
    !calls.length &&
    !type.getConstructSignatures().length &&
    type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Intersection) &&
    type.getProperties().some((p) => !p.name.startsWith("__@"))
  ) {
    const name = `__lib.Record${names.size}`;
    register(name, type);
    return name;
  }
  throw new Unsupported();
}

const lines = [
  "/* Generated by tools/typescript-library.ts. Do not edit.",
  ` * https://github.com/microsoft/TypeScript/tree/${revision}/tsc/internal/bundled/libs`,
  " * Derived from TypeScript declarations, Copyright Microsoft Corporation.",
  " * Licensed under the Apache License, Version 2.0.",
  " * https://www.apache.org/licenses/LICENSE-2.0 */"
];
for (const [name, type] of declarations) {
  let definition: string[];
  if (type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Intersection)) {
    const members: string[] = [];
    for (const member of type.getProperties()) {
      if (!/^[$a-zA-Z_][$\w]*$/.test(member.name) || member.name.startsWith("__@")) {
        continue;
      }
      try {
        const optional = member.flags & ts.SymbolFlags.Optional;
        const value = checker.getTypeOfSymbol(member);
        const declared = member.valueDeclaration;
        const explicitAny =
          declared &&
          ts.isPropertySignature(declared) &&
          declared.type?.kind === ts.SyntaxKind.AnyKeyword;
        const text = explicitAny
          ? "any"
          : optional && value.isUnion()
            ? value.types
                .filter((t) => !(t.flags & ts.TypeFlags.Undefined))
                .map(render)
                .join(" | ")
            : render(value);
        members.push(`${member.name}${optional ? "?" : ""}: ${text};`);
      } catch (error) {
        if (!(error instanceof Unsupported)) {
          throw error;
        }
      }
    }
    if (!members.length) {
      continue;
    }
    definition = ["{", ...members, "}"];
  } else {
    try {
      definition = [render(type)];
    } catch (error) {
      if (error instanceof Unsupported) {
        continue;
      }
      throw error;
    }
  }
  lines.push(
    `{${JSON.stringify(name)}, ${Number(generics.has(name))},`,
    ...definition.map((line) => `    ${JSON.stringify(line)}`),
    "},"
  );
}
fs.writeFileSync(
  path.join(import.meta.dirname, "../src/compiler/library.inc"),
  lines.join("\n") + "\n"
);
