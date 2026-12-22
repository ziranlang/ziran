// Compiles every published TypeScript entry and compares what its image says
// about each export with the source: calls, `new`, generics, optional and rest
// parameters, members and exported types. A user of the package sees only the
// image, so whatever it leaves out is lost to them.
//
//   node tests/compiler/exported_types.ts [module...]
import { execFile } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { promisify } from "node:util";
import ts from "typescript";

const root = path.resolve(import.meta.dirname, "../..");
const run = promisify(execFile);
// Known losses, each with the reason it is allowed. An entry that no longer
// differs must be removed.
const accepted: Record<string, string> = JSON.parse(
  fs.readFileSync(path.join(import.meta.dirname, "exported_types.json"), "utf8")
);

interface Entry {
  name: string;
  source: string;
  declaration: string;
}

const chosen = process.argv.slice(2);
const work = fs.mkdtempSync(path.join(os.tmpdir(), "exported-types-"));
const entries: Entry[] = [];
const declarations: [string, string][] = [];
for (const module of fs.readdirSync(path.join(root, "modules")).sort()) {
  const manifest = path.join(root, "modules", module, "zx-package.json");
  if (!fs.existsSync(manifest)) {
    continue;
  }
  const { entries: listed } = JSON.parse(fs.readFileSync(manifest, "utf8"));
  for (const [name, entry] of Object.entries<{ source: string }>(listed)) {
    const source = path.join(root, "modules", module, entry.source);
    if (/\.tsx?$/.test(source)) {
      if (!chosen.length || chosen.includes(module)) {
        const id = `${module}/${name}`;
        const declaration = path.join(work, "image", `${id}.zx.d.ts`);
        entries.push({ name: id, source, declaration });
      }
    } else {
      declarations.push([source, path.join(root, "modules", module, `${name}.d.ts`)]);
    }
  }
}

async function compile(entry: Entry) {
  const image = entry.declaration.slice(0, -".d.ts".length);
  fs.mkdirSync(path.dirname(image), { recursive: true });
  await run(
    path.join(root, "build/ziran-compile"),
    ["build", entry.source, "-o", image],
    { cwd: root, env: { ...process.env, ZIRAN_ROOT: root }, timeout: 300000 }
  );
}

const waiting = [...entries];
await Promise.all(
  Array.from({ length: 4 }, async () => {
    for (let entry = waiting.shift(); entry; entry = waiting.shift()) {
      await compile(entry);
    }
  })
);

// C entries carry their types beside them under the entry name. Sources import
// them by file name, so lay the declarations out that way.
const overlay = path.join(work, "source");
for (const [source, declaration] of declarations) {
  if (fs.existsSync(declaration)) {
    const target = path.join(overlay, path.relative(root, `${source}.d.ts`));
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.copyFileSync(declaration, target);
  }
}

const base = ts.parseJsonConfigFileContent(
  ts.readConfigFile(path.join(root, "tsconfig.json"), ts.sys.readFile).config,
  ts.sys,
  root
);
const globals = base.fileNames.filter((file) => file.endsWith(".d.ts"));
const program = ts.createProgram(
  [...globals, ...entries.flatMap((entry) => [entry.source, entry.declaration])],
  { ...base.options, rootDirs: [root, overlay] }
);
const checker = program.getTypeChecker();

function exportsOf(file: string) {
  const source = program.getSourceFile(file);
  const symbol = source && checker.getSymbolAtLocation(source);
  const found = new Map<string, ts.Symbol>();
  for (const item of symbol ? checker.getExportsOfModule(symbol) : []) {
    found.set(
      item.name,
      item.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(item) : item
    );
  }
  return { source, found };
}

const vague = ts.TypeFlags.Any | ts.TypeFlags.Unknown;
// Members the language gives every function, not ones the package wrote.
const implied = new Set(["prototype"]);

function signature(item: ts.Signature, at: ts.Node) {
  const parameters = item.getParameters();
  const rest = parameters.some((parameter) => {
    const node = parameter.valueDeclaration;
    return !!node && ts.isParameter(node) && !!node.dotDotDotToken;
  });
  const optional = parameters.filter((parameter) => {
    const node = parameter.valueDeclaration;
    return !!node && ts.isParameter(node) && checker.isOptionalParameter(node);
  }).length;
  const generic = item.getTypeParameters()?.length ?? 0;
  const result = checker.getReturnTypeOfSignature(item);
  return {
    text: `${parameters.length} parameters, ${optional} optional${rest ? ", rest" : ""}${generic ? `, ${generic} generic` : ""}`,
    parameters: parameters.map((p) => checker.getTypeOfSymbolAtLocation(p, at)),
    result
  };
}

/* Images have no form for a rendered element, `never` or `{ [key: string]: T }`.
 * They read back as `any`, which refuses nothing. */
function unspoken(type: ts.Type): boolean {
  if (type.isUnion()) {
    return type.types.some(unspoken);
  }
  return (
    !!(type.flags & ts.TypeFlags.Never) ||
    type.symbol?.name === "Element" ||
    checker.getIndexInfosOfType(type).length > 0
  );
}

const losses: string[] = [];

function compare(
  where: string,
  want: ts.Type,
  have: ts.Type,
  at: ts.Node,
  depth: number
) {
  if (want.flags & vague) {
    return;
  }
  if (have.flags & ts.TypeFlags.Any && unspoken(want)) {
    return;
  }
  if (have.flags & vague) {
    losses.push(
      `${where}: type is lost, reads ${checker.typeToString(have)} for ${checker.typeToString(want)}`
    );
    return;
  }
  if (!(want.flags & ts.TypeFlags.Object) || !(have.flags & ts.TypeFlags.Object)) {
    return;
  }
  for (const [word, list] of [
    ["call", (t: ts.Type) => t.getCallSignatures()],
    ["new", (t: ts.Type) => t.getConstructSignatures()]
  ] as const) {
    const wanted = list(want);
    const given = list(have);
    const texts = given.map((item) => signature(item, at).text);
    for (const [index, item] of wanted.entries()) {
      const details = signature(item, at);
      if (!texts.includes(details.text)) {
        losses.push(
          `${where}: ${word}(${details.text}) became ${texts.join("; ") || "nothing"}`
        );
      } else if (depth < 2 && wanted.length === given.length) {
        const other = signature(given[index], at);
        compare(`${where} ${word} result`, details.result, other.result, at, depth + 1);
        details.parameters.forEach((type, k) => {
          if (other.parameters[k]) {
            compare(
              `${where} ${word} argument ${k}`,
              type,
              other.parameters[k],
              at,
              depth + 1
            );
          }
        });
      }
    }
  }
  if (depth < 2 && !checker.isArrayType(want)) {
    for (const member of want.getProperties()) {
      const hidden =
        ts.getCombinedModifierFlags(member.valueDeclaration ?? ({} as ts.Declaration)) &
        (ts.ModifierFlags.Private | ts.ModifierFlags.Protected);
      if (hidden || implied.has(member.name) || member.name.startsWith("__")) {
        continue;
      }
      const other = have.getProperty(member.name);
      if (!other) {
        losses.push(`${where}.${member.name}: member is lost`);
        continue;
      }
      compare(
        `${where}.${member.name}`,
        checker.getTypeOfSymbolAtLocation(member, at),
        checker.getTypeOfSymbolAtLocation(other, at),
        at,
        depth + 1
      );
    }
  }
}

for (const entry of entries) {
  const source = exportsOf(entry.source);
  const image = exportsOf(entry.declaration);
  for (const [name, want] of source.found) {
    const where = `${entry.name} ${name}`;
    const have = image.found.get(name);
    if (want.flags & ts.SymbolFlags.Type) {
      if (!have || !(have.flags & ts.SymbolFlags.Type)) {
        losses.push(`${where}: exported type is lost`);
      } else {
        compare(
          `${where} type`,
          checker.getDeclaredTypeOfSymbol(want),
          checker.getDeclaredTypeOfSymbol(have),
          image.source!,
          0
        );
      }
    }
    if (want.flags & ts.SymbolFlags.Value) {
      if (!have || !(have.flags & ts.SymbolFlags.Value)) {
        losses.push(`${where}: exported value is lost`);
      } else {
        compare(
          where,
          checker.getTypeOfSymbolAtLocation(want, source.source!),
          checker.getTypeOfSymbolAtLocation(have, image.source!),
          image.source!,
          0
        );
      }
    }
  }
}

fs.rmSync(work, { recursive: true });
const places = new Set(losses.map((loss) => loss.split(":")[0]));
const found = [...new Set(losses)].filter((loss) => !(loss.split(":")[0] in accepted));
for (const place of chosen.length ? [] : Object.keys(accepted)) {
  if (!places.has(place)) {
    found.push(`${place}: no longer differs, remove it from exported_types.json`);
  }
}
for (const loss of found) {
  console.error(loss);
}
if (found.length) {
  console.error(`FAIL ${found.length} losses in ${entries.length} entries`);
  process.exit(1);
}
console.log(`PASS ${entries.length} entries keep the types of their source`);
