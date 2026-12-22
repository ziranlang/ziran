#!/usr/bin/env node
// Fail when a public type of a module became less precise.
//
//   node tools/compare-types.cjs [--since MESSAGE] [--allow FILE] [MODULE...]   from the SDK root
//   node tools/compare-types.cjs --dirs BEFORE AFTER [--allow FILE] [MODULE...]
//
// The first form compares each module's *.d.ts in the working tree with the same
// files at its HEAD, so it guards a regeneration before the commit. With --since
// it compares with the parent of the module's last commit whose message contains
// MESSAGE. The second form compares two folders that hold one folder per module.
//
// For every exported name it compares: the name itself, its members, the number
// of `any` and `unknown`, constructors, call signatures (overloads), rest
// parameters, optional parameters and members, type parameters and type guards. Members of
// a base interface count as members, so an `extends` written out is no change.
// --allow FILE lists accepted losses, one "MODULE/FILE NAME" a line; # comments.
// A name that was wholly untyped before, `any` or `(...args: any[]) => any`, can
// only become more precise: any other type is accepted for it.
// Exit status 1: at least one name was lost or is less precise.
const fs = require("fs"),
  path = require("path"),
  os = require("os"),
  { execFileSync } = require("child_process");
const ts = require(path.join(process.cwd(), "node_modules/typescript"));
const K = ts.SyntaxKind;
const args = process.argv.slice(2);
function option(name, count = 1) {
  const at = args.indexOf(name);
  return at < 0 ? undefined : args.splice(at, count + 1).slice(1);
}
const dirs = option("--dirs", 2),
  since = option("--since")?.[0],
  allowFile = option("--allow")?.[0];
// "MODULE/FILE NAME" accepts every loss of that name; "MODULE/FILE NAME KIND"
// accepts only losses of that kind (any, unknown, constructors, signatures, rest,
// optional, type, members, missing), so a different loss still fails.
const allowed = new Map();
for (const line of (allowFile ? fs.readFileSync(allowFile, "utf8") : "").split("\n")) {
  const [file, name, kind] = line.replace(/#.*/, "").trim().split(/\s+/);
  if (!file) continue;
  const key = `${file} ${name}`;
  if (!allowed.has(key)) allowed.set(key, new Set());
  allowed.get(key).add(kind ?? "*");
}
const declaration = (f) =>
  f.endsWith(".d.ts") &&
  !f.endsWith(".types.d.ts") &&
  !/(^|\/)(build|tests?|node_modules)\//.test(f);

// The two sides: module -> file -> text.
function folder(root) {
  const modules = new Map();
  for (const m of fs.readdirSync(root)) {
    if (args.length && !args.includes(m)) continue;
    if (!fs.statSync(path.join(root, m)).isDirectory()) continue;
    const files = new Map();
    for (const f of fs.readdirSync(path.join(root, m), { recursive: true }))
      if (declaration(f)) files.set(f, fs.readFileSync(path.join(root, m, f), "utf8"));
    modules.set(m, files);
  }
  return modules;
}
function committed(root, after) {
  const modules = new Map();
  for (const m of after.keys()) {
    const git = (...a) =>
      execFileSync("git", ["--no-optional-locks", "-C", path.join(root, m), ...a], {
        encoding: "utf8",
        maxBuffer: 1 << 28
      });
    let revision = "HEAD";
    if (since) {
      const found = git(
        "log",
        "-1",
        "--format=%H",
        "--fixed-strings",
        `--grep=${since}`
      ).trim();
      if (found) revision = found + "~1";
    }
    const files = new Map();
    for (const f of git("ls-tree", "-r", "--name-only", revision).split("\n"))
      if (declaration(f)) files.set(f, git("show", `${revision}:${f}`));
    modules.set(m, files);
  }
  return modules;
}

function measure(modules, label) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), `compare-types-${label}-`));
  try {
    const list = [];
    for (const [m, files] of modules)
      for (const [f, text] of files) {
        const file = path.join(root, m, f);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, text);
        list.push([m + "/" + f, file]);
      }
    const program = ts.createProgram(
      list.map((x) => x[1]),
      { noLib: true, noResolve: false, types: [], module: 99, moduleResolution: 100 }
    );
    const checker = program.getTypeChecker();
    const result = new Map();
    for (const [name, file] of list) {
      const symbol = checker.getSymbolAtLocation(program.getSourceFile(file));
      const names = new Map();
      if (symbol)
        for (const exported of checker.getExportsOfModule(symbol)) {
          const target =
            exported.flags & ts.SymbolFlags.Alias
              ? checker.getAliasedSymbol(exported)
              : exported;
          names.set(exported.name, facts(target, checker));
        }
      result.set(name, names);
    }
    return result;
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
}
// `any`, or a function of any arguments that returns any.
function untyped(d) {
  const isAny = (t) => !t || t.kind === K.AnyKeyword;
  if (ts.isTypeAliasDeclaration(d)) return d.type.kind === K.AnyKeyword;
  const f = ts.isFunctionDeclaration(d)
    ? d
    : ts.isVariableDeclaration(d) && d.type && ts.isFunctionTypeNode(d.type)
      ? d.type
      : undefined;
  if (!f) return ts.isVariableDeclaration(d) && isAny(d.type);
  return (
    f.parameters.length === 1 &&
    !!f.parameters[0].dotDotDotToken &&
    f.parameters[0].type?.getText() === "any[]" &&
    isAny(f.type)
  );
}
// What a name says about itself. References to other named types are not
// followed: those are compared under their own names.
function facts(symbol, checker) {
  const f = {
    any: 0,
    unknown: 0,
    constructors: 0,
    calls: 0,
    rest: 0,
    optional: 0,
    generic: 0,
    guards: 0,
    members: new Set(),
    untyped: (symbol.declarations ?? []).some(untyped)
  };
  const signature = (n) => {
    if (
      ts.isConstructSignatureDeclaration(n) ||
      ts.isConstructorTypeNode(n) ||
      ts.isConstructorDeclaration(n)
    )
      f.constructors++;
    else f.calls++;
  };
  const seen = new Set();
  function walk(n) {
    if (seen.has(n)) return;
    seen.add(n);
    if (n.kind === K.AnyKeyword) f.any++;
    if (n.kind === K.UnknownKeyword) f.unknown++;
    if (
      ts.isConstructSignatureDeclaration(n) ||
      ts.isConstructorTypeNode(n) ||
      ts.isConstructorDeclaration(n) ||
      ts.isCallSignatureDeclaration(n) ||
      ts.isFunctionTypeNode(n) ||
      ts.isMethodSignature(n) ||
      ts.isMethodDeclaration(n) ||
      ts.isFunctionDeclaration(n)
    )
      signature(n);
    if (ts.isParameter(n) && n.dotDotDotToken) f.rest++;
    if (
      (ts.isParameter(n) || ts.isPropertySignature(n) || ts.isMethodSignature(n)) &&
      n.questionToken
    )
      f.optional++;
    if (ts.isTypeParameterDeclaration(n) && !ts.isMappedTypeNode(n.parent)) f.generic++;
    // `value is T` and `asserts value` narrow a caller's types; `boolean` does not.
    if (ts.isTypePredicateNode(n)) f.guards++;
    if (
      (ts.isPropertySignature(n) ||
        ts.isMethodSignature(n) ||
        ts.isIndexSignatureDeclaration(n)) &&
      n.parent
    )
      f.members.add(n.name ? (n.name.text ?? n.name.getText()) : "[index]");
    ts.forEachChild(n, walk);
  }
  for (const d of symbol.declarations ?? []) {
    walk(d);
    if (ts.isInterfaceDeclaration(d))
      for (const p of checker.getPropertiesOfType(
        checker.getDeclaredTypeOfSymbol(symbol)
      ))
        for (const declared of p.declarations ?? []) walk(declared);
  }
  return f;
}

const after = folder(dirs ? dirs[1] : "modules");
const before = dirs ? folder(dirs[0]) : committed("modules", after);
const old = measure(before, "before"),
  now = measure(after, "after");
let compared = 0,
  lost = 0,
  more = 0,
  accepted = 0;
for (const [file, names] of old) {
  const current = now.get(file);
  for (const [name, a] of names) {
    compared++;
    const b = current?.get(name);
    const problems = [];
    if (!b) problems.push(current ? "missing" : "missing with its file");
    else if (a.untyped && !b.untyped) {
      more++;
      continue;
    } else {
      if (b.any > a.any) problems.push(`any ${a.any} -> ${b.any}`);
      if (b.unknown > a.unknown && b.any + b.unknown > a.any + a.unknown)
        problems.push(`unknown ${a.unknown} -> ${b.unknown}`);
      if (b.constructors < a.constructors)
        problems.push(`constructors ${a.constructors} -> ${b.constructors}`);
      if (b.calls < a.calls) problems.push(`signatures ${a.calls} -> ${b.calls}`);
      if (b.rest < a.rest) problems.push(`rest parameters ${a.rest} -> ${b.rest}`);
      if (b.optional < a.optional)
        problems.push(`optional ${a.optional} -> ${b.optional}`);
      if (b.generic < a.generic)
        problems.push(`type parameters ${a.generic} -> ${b.generic}`);
      if (b.guards < a.guards) problems.push(`type guards ${a.guards} -> ${b.guards}`);
      const members = [...a.members].filter((m) => !b.members.has(m));
      if (members.length)
        problems.push(
          `members gone: ${members.slice(0, 8).join(", ")}${members.length > 8 ? " …" : ""}`
        );
    }
    const kinds = allowed.get(`${file.replace(/\.d\.ts$/, "")} ${name}`);
    const remaining = kinds?.has("*")
      ? []
      : problems.filter((p) => !kinds || ![...kinds].some((k) => p.startsWith(k)));
    if (!problems.length) continue;
    if (!remaining.length) {
      accepted++;
      continue;
    }
    problems.splice(0, problems.length, ...remaining);
    lost++;
    console.log(`${file.replace(/\.d\.ts$/, "")} ${name}: ${problems.join("; ")}`);
  }
}
console.log(
  `${old.size} files, ${compared} exported names compared, ${lost} less precise or missing, ${accepted} accepted, ${more} typed for the first time`
);
if (!compared) console.log("nothing was compared");
process.exit(lost || !compared ? 1 : 0);
