// Read the public SDK entry points, including generated bindings for C99 entries.
import fs from "node:fs";
import { execFileSync } from "node:child_process";
import { resolve } from "node:path";
import ts from "typescript";

const { entries, pins } = JSON.parse(fs.readFileSync(0, "utf8"));
const entryItems = Object.entries(entries);
const paths = entryItems.map(([, source]) => source.replace(/\.c$/, ".d.ts"));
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

function readPinned(relPath, optional = false) {
  const parts = relPath.split("/");
  const root = parts.slice(0, 2).join("/");
  const file = relPath.slice(root.length + 1);
  return execFileSync("git", ["-C", root, "show", `${pins[parts[1]]}:${file}`], {
    encoding: "utf8",
    stdio: optional ? ["ignore", "pipe", "ignore"] : ["ignore", "pipe", "inherit"]
  });
}

// A module can have work in progress. Document the revisions selected by the SDK.
const sources = new Map(paths.map((path) => [resolve(path), readPinned(path)]));
const host = ts.createCompilerHost(options);
const read = host.readFile;
host.readFile = (path) => sources.get(resolve(path)) ?? read(path);
const program = ts.createProgram(paths, options, host);
const checker = program.getTypeChecker();
const flags =
  ts.TypeFormatFlags.NoTruncation |
  ts.TypeFormatFlags.UseAliasDefinedOutsideCurrentScope;

function collectReturnErrors(name, type, decl) {
  const notes = [];
  const callSigs = type.getCallSignatures();
  for (const sig of callSigs) {
    const ret = checker.getReturnTypeOfSignature(sig);
    const members = ret.isUnion() ? ret.types : [ret];
    let hasUndefined = false;
    let hasNull = false;
    for (const member of members) {
      if (member.flags & ts.TypeFlags.Undefined) {
        hasUndefined = true;
        continue;
      }
      if (member.flags & ts.TypeFlags.Null) {
        hasNull = true;
        continue;
      }
      const okProp = member.getProperty("ok");
      const stateProp = member.getProperty("state");
      const statusProp = member.getProperty("status");
      const errorProp = member.getProperty("error");
      const codeProp = member.getProperty("code");
      const reasonProp = member.getProperty("reason");
      const okText = okProp
        ? checker.typeToString(
            checker.getTypeOfSymbolAtLocation(okProp, decl),
            decl,
            flags
          )
        : "";
      const stateText = stateProp
        ? checker.typeToString(
            checker.getTypeOfSymbolAtLocation(stateProp, decl),
            decl,
            flags
          )
        : "";
      const statusText = statusProp
        ? checker.typeToString(
            checker.getTypeOfSymbolAtLocation(statusProp, decl),
            decl,
            flags
          )
        : "";
      const isFailure =
        okText === "false" ||
        (okText === "boolean" && (!!codeProp || !!errorProp || !!reasonProp)) ||
        stateText.includes('"error"') ||
        stateText.includes('"failed"') ||
        stateText.includes('"unavailable"') ||
        (!!stateProp && !!reasonProp) ||
        statusText.includes('"failed"') ||
        statusText.includes('"error"') ||
        (!!errorProp && !okProp && !stateProp && !statusProp);
      if (isFailure) {
        notes.push(`${name} → ${checker.typeToString(member, decl, flags)}`);
      }
    }
    if (hasUndefined) {
      notes.push(`${name} → returns undefined on invalid input or failure`);
    } else if (hasNull) {
      notes.push(`${name} → returns null when absent`);
    }
  }
  return notes;
}

function collectSourceThrows(relPath) {
  const candidates = [relPath];
  if (relPath.endsWith(".ts") || relPath.endsWith(".tsx")) {
    candidates.push(relPath.replace(/\.tsx?$/, ".c"));
  }
  const found = new Set();
  const patterns = [
    /zxv_(type_error|range_error|error)\(\s*"([^"\n]{3,120})"\s*\)/g,
    /zxv_throw\(\s*zxv_string\(\s*"([^"\n]{3,120})"\s*\)\s*\)/g,
    /throw\s+new\s+(TypeError|RangeError|Error)\(\s*["'`]([^"'`\n]{3,120})["'`]/g
  ];
  for (const candidate of candidates) {
    let raw = "";
    try {
      raw = readPinned(candidate, true);
    } catch {
      continue;
    }
    for (const re of patterns) {
      re.lastIndex = 0;
      let match;
      while ((match = re.exec(raw)) !== null) {
        if (match.length === 3) {
          const kind = match[1]
            .replace("type_error", "TypeError")
            .replace("range_error", "RangeError")
            .replace(/^error$/, "Error");
          found.add(`throws ${kind}: ${match[2]}`);
        } else {
          found.add(`throws: ${match[1]}`);
        }
        if (found.size >= 8) {
          break;
        }
      }
      if (found.size >= 8) {
        break;
      }
    }
    if (found.size >= 8) {
      break;
    }
  }
  return [...found];
}

const docs = {};
for (const [i, [key, sourcePath]] of entryItems.entries()) {
  const file = program.getSourceFile(paths[i]);
  if (!file || program.getSyntacticDiagnostics(file).length) {
    throw new Error(`Check declarations for ${key}`);
  }
  const values = [];
  const functions = [];
  const constants = [];
  const errorSet = new Set();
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
    const isCallable =
      type.getCallSignatures().length > 0 || type.getConstructSignatures().length > 0;
    if (isCallable) {
      functions.push({ name: symbol.name, signature });
      for (const note of collectReturnErrors(symbol.name, type, decl)) {
        errorSet.add(note);
      }
    } else {
      constants.push({ name: symbol.name, signature });
    }
  }
  if (!values.length) {
    throw new Error(`Missing exports for ${key}`);
  }
  for (const thrown of collectSourceThrows(sourcePath)) {
    errorSet.add(thrown);
  }
  const types = file.statements
    .filter(
      (node) =>
        ts.isTypeAliasDeclaration(node) ||
        ts.isInterfaceDeclaration(node) ||
        (ts.isImportDeclaration(node) && node.importClause?.isTypeOnly)
    )
    .map((node) => node.getText(file));
  docs[key] = { values, functions, constants, types, errors: [...errorSet] };
}
process.stdout.write(JSON.stringify(docs));
