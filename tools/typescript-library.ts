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
// Resolve the default instantiations through Microsoft's declarations. This
// keeps optional type arguments, inherited properties and merged interfaces
// consistent with the declaration set at the pinned revision.
const standard = [
  "ArrayBuffer",
  "ArrayBufferLike",
  "SharedArrayBuffer",
  "DataView",
  "Int8Array",
  "Uint8Array",
  "Uint8ClampedArray",
  "Int16Array",
  "Uint16Array",
  "Int32Array",
  "Uint32Array",
  "Float16Array",
  "Float32Array",
  "Float64Array",
  "BigInt64Array",
  "BigUint64Array",
  "SuppressedError",
  "DisposableStack",
  "AsyncDisposableStack",
  "ImportCallOptions",
  "ImportAttributes",
  "ClassDecoratorContext",
  "ClassMethodDecoratorContext",
  "ClassAccessorDecoratorContext",
  "ClassFieldDecoratorContext",
  "ClassGetterDecoratorContext",
  "ClassSetterDecoratorContext",
  "DecoratorContext",
  "ClassMemberDecoratorContext",
  "DecoratorMetadata",
  "DecoratorMetadataObject",
  "ArrayBufferTypes",
  "WeakKeyTypes"
];
const instances = path.join(directory, "standard-instances.d.ts");
const options: ts.CompilerOptions = {
  noLib: true,
  strict: true,
  target: ts.ScriptTarget.ESNext
};
const host = ts.createCompilerHost(options);
const read = host.readFile;
host.readFile = (file) =>
  file === instances
    ? standard.map((name, i) => `type __Standard${i} = ${name};`).join("\n")
    : read(file);
const program = ts.createProgram([...paths, instances], options, host);
const checker = program.getTypeChecker();
const declarations = new Map<string, ts.Type>();
const names = new Map<ts.Type, string>();
const generics = new Set<string>();

function register(name: string, type: ts.Type) {
  declarations.set(name, type);
  if (type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Intersection)) {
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

const defaults = program.getSourceFile(instances)!;
const standardTypes = new Map<ts.Symbol, string>();
const instantiations = new Map<string, string>();
for (const [index, statement] of defaults.statements.entries()) {
  if (!ts.isTypeAliasDeclaration(statement)) {
    throw Error("Unexpected standard declaration");
  }
  const type = checker.getTypeFromTypeNode(statement.type);
  if (type.flags & ts.TypeFlags.Any) {
    throw Error(`Unresolved library type ${standard[index]}`);
  }
  register(standard[index], type);
  if (type.symbol && !(type.flags & ts.TypeFlags.Intersection)) {
    standardTypes.set(type.symbol, standard[index]);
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
      ts.TypeFlags.Unknown |
      ts.TypeFlags.ESSymbol |
      ts.TypeFlags.BigInt)
  ) {
    return checker.typeToString(type);
  }
  if (type.flags & ts.TypeFlags.NonPrimitive) {
    return "object";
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
  if (type.isTypeParameter() && checker.typeToString(type) === "this") {
    const constraint = checker.getBaseConstraintOfType(type);
    if (constraint?.symbol && standardTypes.has(constraint.symbol)) {
      return standardTypes.get(constraint.symbol)!;
    }
  }
  if (type.symbol?.name === "Promise" && type.flags & ts.TypeFlags.Object) {
    return `Promise<${render(checker.getTypeArguments(type as ts.TypeReference)[0])}>`;
  }
  if (checker.isArrayType(type)) {
    const container = type.symbol?.name === "ReadonlyArray" ? "ReadonlyArray" : "Array";
    return `${container}<${render(checker.getTypeArguments(type as ts.TypeReference)[0])}>`;
  }
  // Iterator helpers recursively change their element type (e.g. chunks).
  // They need generic signatures in the frontend, not structural expansion.
  if (
    type.symbol?.name.includes("Iterator") ||
    type.symbol?.name === "PromiseLike" ||
    checker.isTupleType(type)
  ) {
    throw new Unsupported();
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
      const parameter =
        decl.type?.kind === ts.SyntaxKind.AnyKeyword
          ? "any"
          : render(checker.getTypeOfSymbol(p));
      return `${p.name}${decl.questionToken ? "?" : ""}: ${parameter}`;
    });
    const result =
      call.declaration &&
      "type" in call.declaration &&
      call.declaration.type?.kind === ts.SyntaxKind.AnyKeyword
        ? "any"
        : render(call.getReturnType());
    return `(${args.join(", ")}) => ${result}`;
  }
  if (
    !calls.length &&
    !type.getConstructSignatures().length &&
    type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Intersection) &&
    type.getProperties().some((p) => !p.name.startsWith("__@"))
  ) {
    // Instantiated iterator, buffer and view methods recursively refer to
    // fresh compiler Type objects with the same symbol and type arguments.
    // Reuse their structural declaration without merging anonymous records.
    let key: string | undefined;
    if (type.symbol && !type.symbol.name.startsWith("__")) {
      key = checker.typeToString(
        type,
        undefined,
        ts.TypeFormatFlags.NoTruncation | ts.TypeFormatFlags.UseFullyQualifiedType
      );
      const existing = instantiations.get(key);
      if (existing) {
        return existing;
      }
    }
    const name = `__lib.Record${names.size}`;
    if (key) {
      instantiations.set(key, name);
    }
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
  if (declarations.size > 2000) {
    throw Error("Unbounded recursive library expansion: " + checker.typeToString(type));
  }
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
    const index = checker.getIndexTypeOfType(type, ts.IndexKind.String);
    if (index) {
      try {
        members.push(`[key: string]: ${render(index)};`);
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
const output = lines.join("\n") + "\n";
const references = new Set(output.match(/__lib\.Record\d+/g));
for (const key of references) {
  if (!output.includes(`{"${key}",`)) {
    throw Error(`Unresolved declaration ${key}`);
  }
}
fs.writeFileSync(
  path.join(import.meta.dirname, "../src/compiler/frontends/typescript/library.inc"),
  output
);
