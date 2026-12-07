import ts from "typescript";
import fs from "node:fs";
import path from "node:path";
import { root } from "./native.ts";
import {
  OP,
  decode,
  type ZxProgram,
  type ZxModule,
  type ZxFunction,
} from "../zx/format.ts";

const BUILTINS = {
  print: 0, signal: 1, String: 2, today: 3, readData: 12, writeData: 13, parseJson: 17,
  readDocument: 23, writeDocument: 24, localTime: 25,
  randomId: 26, viewport: 27, bounds: 28, service: 29,
};
const MATH = { floor: 5, ceil: 6, trunc: 7, abs: 8, sqrt: 9, min: 10, max: 11 };
const STANDARD = {
  JSON: {parse: 15, stringify: 16}, Date: {now: 18},
  Array: {isArray: 20}, Object: {keys: 21}, String: {fromCharCode: 22},
};
const BINARY = {
  "+": 0,
  "-": 1,
  "*": 2,
  "/": 3,
  "%": 4,
  "**": 5,
  "===": 6,
  "!==": 7,
  "<": 8,
  "<=": 9,
  ">": 10,
  ">=": 11,
  "&": 12, "|": 13, "^": 14, "<<": 15, ">>": 16, ">>>": 17,
};
const primitiveTypes = new Set([0, 1, 2, 3, 4, 5, 6, 7]);
export function compile(input: string): ZxProgram {
  const entry = path.resolve(input);
  if (!fs.existsSync(entry)) throw Error(`source does not exist: ${entry}`);
  const options: ts.CompilerOptions = {
    target: ts.ScriptTarget.ES2022,
    module: ts.ModuleKind.ESNext,
    moduleResolution: ts.ModuleResolutionKind.Bundler,
    jsx: ts.JsxEmit.Preserve,
    strict: true,
    noEmit: true,
    skipLibCheck: true,
    types: [],
    lib: ["lib.es2022.d.ts"],
    allowImportingTsExtensions: true,
  };
  const host = ts.createCompilerHost(options),
    binarySources = new Map();
  host.resolveModuleNames = (names, containing) =>
    names.map((name) => {
      if (name.endsWith(".zx")) {
        const image = path.resolve(path.dirname(containing), name),
          declaration = image + ".d.ts";
        if (fs.existsSync(image) && fs.existsSync(declaration)) {
          binarySources.set(declaration, image);
          return { resolvedFileName: declaration, extension: ts.Extension.Dts };
        }
      }
      if (name === "ziran" || name === "ziran/ui" || name === "ziran/host")
        return {
          resolvedFileName: path.join(root, "types/ziran-core.d.ts"),
          extension: ts.Extension.Dts,
        };
      return ts.resolveModuleName(name, containing, options, host)
        .resolvedModule;
    });
  const program = ts.createProgram(
    [entry, path.join(root, "types/ziran-core.d.ts")],
    options,
    host,
  );
  const errors = ts
    .getPreEmitDiagnostics(program)
    .filter((d) => d.category === ts.DiagnosticCategory.Error);
  if (errors.length)
    throw Error(
      ts.formatDiagnosticsWithColorAndContext(errors, {
        getCanonicalFileName: (p) => p,
        getCurrentDirectory: () => process.cwd(),
        getNewLine: () => "\n",
      }),
    );
  const checker = program.getTypeChecker(),
    strings = [],
    resources = [],
    resourceFiles = new Map<string,number>(),
    stringMap = new Map(),
    modules = [],
    functions = [],
    globalSymbols = new Map(),
    moduleMap = new Map(),
    visiting = new Set();
  const string = (s) => {
    s = String(s);
    if (!stringMap.has(s)) {
      stringMap.set(s, strings.length);
      strings.push(s);
    }
    return stringMap.get(s);
  };
  function fail(node: ts.Node, message: string): never {
    const sf = node.getSourceFile();
    const pos = sf.getLineAndCharacterOfPosition(node.getStart());
    throw Error(
      `${sf.fileName}:${pos.line + 1}:${pos.character + 1}: ${message}`,
    );
  }
  function resolveSymbol(s: ts.Symbol | undefined) {
    // Each text import owns a resource slot, even though wildcard declarations
    // make the type checker resolve their aliases to the same ambient symbol.
    while (s?.flags & ts.SymbolFlags.Alias) {
      if (s.declarations?.some(d => ts.isImportClause(d) &&
          /\.(txt|png|webp)$/.test((d.parent.moduleSpecifier as ts.StringLiteral).text))) return s;
      s = checker.getImmediateAliasedSymbol(s);
    }
    return s;
  }
  function symbol(node: ts.Node) { return resolveSymbol(checker.getSymbolAtLocation(node)); }
  function kind(type: ts.Type): number {
    const f = type.flags;
    if (f & (ts.TypeFlags.Any | ts.TypeFlags.Unknown)) return 255;
    if (f & ts.TypeFlags.NumberLike) return 1;
    if (f & ts.TypeFlags.BooleanLike) return 2;
    if (f & ts.TypeFlags.StringLike) return 3;
    if (f & (ts.TypeFlags.Void | ts.TypeFlags.Undefined | ts.TypeFlags.Never))
      return 0;
    if (f & ts.TypeFlags.Null) return 7;
    if (type.isUnion()) {
      const kinds = new Set(type.types.map(kind));
      return kinds.size === 1 ? [...kinds][0] : 255;
    }
    if (type.getCallSignatures().length) return 6;
    if (checker.isArrayType(type) || checker.isTupleType(type)) return 4;
    if (f & ts.TypeFlags.Object) return 5;
    return 255;
  }
  function declarationType(
    type: ts.Type,
    node: ts.Node,
    seen = new Set<ts.Type>(),
  ): string {
    if (seen.has(type)) fail(node, "recursive public types are unsupported");
    const next = new Set(seen).add(type);
    if (type.isUnion())
      return type.types.map((t) => declarationType(t, node, next)).join(" | ");
    if (checker.isArrayType(type))
      return `Array<${declarationType(checker.getTypeArguments(type as ts.TypeReference)[0], node, next)}>`;
    if (checker.isTupleType(type))
      return `[${checker
        .getTypeArguments(type as ts.TypeReference)
        .map((t) => declarationType(t, node, next))
        .join(", ")}]`;
    if (type.getProperty("__ziranElement")) return 'import("ziran").Element';
    const calls = type.getCallSignatures();
    if (calls.length > 1)
      fail(node, "overloaded public functions are unsupported");
    if (calls.length) {
      const sig = calls[0];
      if (sig.typeParameters?.length)
        fail(node, "generic public functions are unsupported");
      const params = sig.parameters.map((p, i) => {
        const decl = (p.valueDeclaration ?? node) as ts.ParameterDeclaration;
        return `${p.name || "arg" + i}${decl.questionToken || decl.initializer ? "?" : ""}: ${declarationType(checker.getTypeOfSymbolAtLocation(p, decl), decl, next)}`;
      });
      return `(${params.join(", ")}) => ${declarationType(checker.getReturnTypeOfSignature(sig), node, next)}`;
    }
    if (type.flags & ts.TypeFlags.Object)
      return `{ ${type
        .getProperties()
        .map(
          (p) =>
            `${JSON.stringify(p.name)}${p.flags & ts.SymbolFlags.Optional ? "?" : ""}: ${declarationType(checker.getTypeOfSymbolAtLocation(p, p.valueDeclaration ?? node), node, next)}`,
        )
        .join("; ")} }`;
    return checker.typeToString(type, node, ts.TypeFormatFlags.NoTruncation);
  }
  function declareNames(name, visit) {
    if (ts.isIdentifier(name)) visit(name);
    else
      for (const e of name.elements) {
        if (ts.isOmittedExpression(e)) continue;
        if (e.dotDotDotToken) fail(e, "rest bindings are unsupported");
        declareNames(e.name, visit);
      }
  }
  function addModule(sf) {
    if (moduleMap.has(sf.fileName)) return moduleMap.get(sf.fileName);
    if (visiting.has(sf.fileName))
      fail(sf, "cyclic module initialization is unsupported");
    visiting.add(sf.fileName);
    const deps = [];
    for (const stmt of sf.statements) {
      if (ts.isImportDeclaration(stmt)) {
        if (stmt.importClause?.isTypeOnly || (stmt.importClause && !stmt.importClause.name &&
            stmt.importClause.namedBindings && ts.isNamedImports(stmt.importClause.namedBindings) &&
            stmt.importClause.namedBindings.elements.length > 0 &&
            stmt.importClause.namedBindings.elements.every(e => e.isTypeOnly))) continue;
        const name = (stmt.moduleSpecifier as ts.StringLiteral).text;
        if (name === "ziran" || name === "ziran/ui" || name === "ziran/host") continue;
        if (/\.(css|txt|png|webp)$/.test(name)) {
          if (!name.startsWith(".")) fail(stmt, "resource imports must be relative");
          if (!fs.existsSync(path.resolve(path.dirname(sf.fileName), name)))
            fail(stmt, `resource does not exist: ${name}`);
          if (name.endsWith(".css") && stmt.importClause)
            fail(stmt, "stylesheets use side-effect imports");
          if (!name.endsWith(".css") && (!stmt.importClause?.name || stmt.importClause.namedBindings))
            fail(stmt, "resources use a default import");
          continue;
        }
        const sym = checker.getSymbolAtLocation(stmt.moduleSpecifier),
          source = sym?.declarations?.find(ts.isSourceFile);
        if (!source) fail(stmt, `module ${name} has no compilable source`);
        if (binarySources.has(source.fileName)) {
          deps.push(addBinary(source, binarySources.get(source.fileName)));
          continue;
        }
        if (source.isDeclarationFile)
          fail(
            stmt,
            `module ${name} has declarations but no ZX image or compilable source`,
          );
        deps.push(addModule(source));
      }
      if (ts.isExportDeclaration(stmt) && stmt.moduleSpecifier)
        fail(
          stmt,
          "re-exports are unsupported; import and export a named binding",
        );
    }
    const module = {
      id: string(
        path
          .relative(path.dirname(entry), sf.fileName)
          .replaceAll(path.sep, "/"),
      ),
      source: sf,
      index: modules.length,
      slots: 0,
      exports: [],
      dependencies: deps,
    };
    modules.push(module);
    moduleMap.set(sf.fileName, module);
    visiting.delete(sf.fileName);
    for (const stmt of sf.statements) {
      if (ts.isImportDeclaration(stmt) && /\.(txt|png|webp)$/.test((stmt.moduleSpecifier as ts.StringLiteral).text))
        globalSymbols.set(symbol(stmt.importClause.name), {module: module.index, slot: module.slots++});
      if (ts.isVariableStatement(stmt))
        for (const d of stmt.declarationList.declarations)
          declareNames(d.name, (n) =>
            globalSymbols.set(symbol(n), {
              module: module.index,
              slot: module.slots++,
            }),
          );
      if (ts.isFunctionDeclaration(stmt) && stmt.name)
        globalSymbols.set(symbol(stmt.name), {
          module: module.index,
          slot: module.slots++,
        });
    }
    const exports = checker.getExportsOfModule(checker.getSymbolAtLocation(sf));
    for (let sym of exports) {
      const name = sym.name;
      sym = resolveSymbol(sym);
      const d = sym.valueDeclaration ?? sym.declarations?.find(ts.isImportClause);
      if (!d) continue;
      let loc = globalSymbols.get(sym);
      if (!loc) {
        loc = { module: module.index, slot: module.slots++ };
        globalSymbols.set(sym, loc);
      }
      if (loc.module !== module.index)
        fail(d, "export aliases must refer to local bindings");
      const type = checker.getTypeOfSymbolAtLocation(sym, d),
        k = kind(type);
      if (!primitiveTypes.has(k))
        fail(d, "exported values require a concrete supported type");
      module.exports.push({
        name: string(name),
        slot: loc.slot,
        signature: string(declarationType(type, d)),
        type: k,
      });
    }
    return module;
  }
  function addBinary(sf, image) {
    if (moduleMap.has(sf.fileName)) return moduleMap.get(sf.fileName);
    const p = decode(fs.readFileSync(image)),
      sm = p.strings.map(string),
      mb = modules.length,
      fb = functions.length,
      rb = resources.length;
    resources.push(...p.resources ?? []);
    for (const m of p.modules)
      modules.push({
        ...m,
        id: sm[m.id],
        init: m.init + fb,
        index: modules.length,
        exports: m.exports.map((e) => ({
          ...e,
          name: sm[e.name],
          signature: sm[e.signature],
        })),
      });
    for (const f of p.functions) {
      const code = f.code.map((original) => {
        const op = [...original];
        if (op[0] === OP.STRING || op[0] === OP.SERVICE) op[2] = sm[op[2]];
        if (op[0] === OP.RESOURCE) op[2] += rb;
        if (op[0] === OP.OBJECT)
          for (let i = 2; i < op.length; i += 2) op[i] = sm[op[i]];
        if (op[0] === OP.METHOD) op[3] = sm[op[3]];
        if (op[0] === OP.CLOSURE) op[2] += fb;
        if (op[0] === OP.GLOBAL_GET) op[2] += mb;
        if (op[0] === OP.GLOBAL_SET) op[1] += mb;
        return op;
      });
      functions.push({ ...f, name: sm[f.name], module: f.module + mb, code });
    }
    const target = modules[mb + p.root];
    moduleMap.set(sf.fileName, target);
    for (let sym of checker.getExportsOfModule(
      checker.getSymbolAtLocation(sf),
    )) {
      const name = sym.name;
      if (sym.flags & ts.SymbolFlags.Alias) sym = checker.getAliasedSymbol(sym);
      const exp = target.exports.find((e) => strings[e.name] === name);
      if (!exp) fail(sf, `ZX interface does not export ${name}`);
      globalSymbols.set(sym, { module: target.index, slot: exp.slot });
    }
    return target;
  }
  const main = addModule(program.getSourceFile(entry));
  const tags = new Map(
    [
      ...fs
        .readFileSync(path.join(root, "src/elements.h"), "utf8")
        .matchAll(/\bX\((\w+),\s*(ELEM_\w+)/g),
    ].map((m) => [m[1], m[2]]),
  );
  class FunctionCompiler {
    module: any;
    node: ts.Node;
    parent: FunctionCompiler | null;
    locals = new Map<ts.Symbol, number>();
    captures = new Map<ts.Symbol, number>();
    code: number[][] = [];
    loops: {breaks:number[];continues:number[]}[] = [];
    registers = 0;
    nextLocal = 0;
    fn: ZxFunction;
    index: number;
    constructor(module, node, parent = null, name = "<lambda>") {
      this.module = module;
      this.node = node;
      this.parent = parent;
      this.locals = new Map();
      this.captures = new Map();
      this.code = [];
      this.registers = 0;
      this.nextLocal = 0;
      this.fn = {
        name: string(name),
        module: module.index,
        arity: 0,
        parameters: [],
        result: 0,
        captures: 0,
        locals: 0,
        registers: 0,
        code: this.code,
      };
      this.index = functions.length;
      functions.push(this.fn);
    }
    reg() {
      return this.registers++;
    }
    emit(name, ...args) {
      this.code.push([OP[name], ...args]);
      return this.code.length - 1;
    }
    temp(name, ...args) {
      const d = this.reg();
      this.emit(name, d, ...args);
      return d;
    }
    undef() {
      return this.temp("UNDEFINED");
    }
    num(n) {
      const bytes = Buffer.alloc(8);
      bytes.writeDoubleLE(n);
      return this.temp("NUMBER", bytes.readUInt32LE(0), bytes.readUInt32LE(4));
    }
    str(s) {
      return this.temp("STRING", string(s));
    }
    local(sym) {
      if (!this.locals.has(sym)) this.locals.set(sym, this.nextLocal++);
      return this.locals.get(sym);
    }
    location(sym, node) {
      if (globalSymbols.has(sym))
        return { kind: "GLOBAL", ...globalSymbols.get(sym) };
      if (this.locals.has(sym))
        return { kind: "LOCAL", slot: this.locals.get(sym) };
      if (this.captures.has(sym))
        return { kind: "CAPTURE", slot: this.captures.get(sym) };
      if (this.parent) {
        const source = this.parent.location(sym, node);
        if (source.kind === "GLOBAL") return source;
        const slot = this.captures.size;
        this.captures.set(sym, slot);
        return { kind: "CAPTURE", slot };
      }
      fail(node, `unsupported binding ${node.getText()}`);
    }
    read(sym, node) {
      const l = this.location(sym, node);
      return l.kind === "GLOBAL"
        ? this.temp("GLOBAL_GET", l.module, l.slot)
        : this.temp(l.kind + "_GET", l.slot);
    }
    write(sym, value, node) {
      const l = this.location(sym, node);
      if (l.kind === "GLOBAL") this.emit("GLOBAL_SET", l.module, l.slot, value);
      else this.emit(l.kind + "_SET", l.slot, value);
    }
    cell(sym, node) {
      const l = this.location(sym, node);
      if (l.kind === "GLOBAL")
        fail(node, "global bindings do not need captures");
      return this.temp("CELL_" + l.kind, l.slot);
    }
    closure(node, name) {
      if (ts.isFunctionExpression(node) && node.name)
        fail(
          node,
          "named function expressions are unsupported; use a function declaration",
        );
      if (
        node.asteriskToken ||
        node.modifiers?.some((x) => x.kind === ts.SyntaxKind.AsyncKeyword)
      )
        fail(node, "async and generator functions are unsupported");
      if (node.typeParameters?.length)
        fail(node, "user-defined generic functions are unsupported");
      const child = new FunctionCompiler(this.module, node, this, name);
      for (const p of node.parameters) {
        if (p.dotDotDotToken) fail(p, "rest parameters are unsupported");
        if (ts.isIdentifier(p.name)) child.local(symbol(p.name));
        else child.nextLocal++;
      }
      child.fn.arity = node.parameters.length;
      child.fn.parameters = node.parameters.map((p) =>
        p.questionToken || p.initializer
          ? 255
          : kind(checker.getTypeAtLocation(p.name)),
      );
      child.fn.result = kind(
        checker.getReturnTypeOfSignature(
          checker.getSignatureFromDeclaration(node),
        ),
      );
      for (let i = 0; i < node.parameters.length; i++) {
        const p = node.parameters[i];
        let value = child.temp("LOCAL_GET", i);
        if (p.initializer) {
          const condition = child.temp("BINARY", 6, value, child.undef());
          const skip = child.emit("BRANCH", condition, 0);
          value = child.expr(p.initializer);
          child.emit("LOCAL_SET", i, value);
          child.code[skip][2] = child.code.length;
          value = child.temp("LOCAL_GET", i);
        }
        if (!ts.isIdentifier(p.name)) child.bind(p.name, value, false);
      }
      if (ts.isBlock(node.body)) child.block(node.body.statements);
      else child.emit("RETURN", child.expr(node.body));
      child.finish();
      return this.temp(
        "CLOSURE",
        child.index,
        ...[...child.captures.keys()].map((s) => this.cell(s, node)),
      );
    }
    thunk(node) {
      const child = new FunctionCompiler(this.module, node, this, "<binding>");
      child.fn.result = kind(checker.getTypeAtLocation(node));
      child.emit("RETURN", child.expr(node));
      child.finish();
      return this.temp(
        "CLOSURE",
        child.index,
        ...[...child.captures.keys()].map((s) => this.cell(s, node)),
      );
    }
    bind(name, value, global) {
      if (ts.isIdentifier(name)) {
        const sym = symbol(name);
        if (!global) this.local(sym);
        this.write(sym, value, name);
        return;
      }
      let i = 0;
      for (const e of name.elements) {
        if (ts.isOmittedExpression(e)) {
          i++;
          continue;
        }
        if (e.dotDotDotToken) fail(e, "rest bindings are unsupported");
        const key = ts.isArrayBindingPattern(name)
          ? this.num(i++)
          : this.str(e.propertyName?.text ?? e.name.text);
        let item = this.temp("GET", value, key);
        if (e.initializer) {
          const condition = this.temp("BINARY", 6, item, this.undef());
          const skip = this.emit("BRANCH", condition, 0);
          this.emit("MOVE", item, this.expr(e.initializer));
          this.code[skip][2] = this.code.length;
        }
        this.bind(e.name, item, global);
      }
    }
    builtin(node) {
      if (ts.isIdentifier(node)) {
        const s = symbol(node);
        const sf = s?.declarations?.[0]?.getSourceFile().fileName;
        if (
          node.text === "String" &&
          sf &&
          /[/\\]lib\.[^/\\]+\.d\.ts$/.test(sf)
        )
          return 2;
        if (
          sf === path.join(root, "types/ziran-core.d.ts") &&
          node.text in BUILTINS
        )
          return BUILTINS[node.text];
        if (
          sf === path.join(root, "types/ziran-core.d.ts") &&
          s?.name in BUILTINS
        )
          return BUILTINS[s.name];
      }
      if (
        ts.isPropertyAccessExpression(node) &&
        ts.isIdentifier(node.expression) &&
        node.expression.text === "Math" &&
        symbol(node.expression)?.declarations?.[0]?.getSourceFile()
          .isDeclarationFile &&
        node.name.text in MATH
      )
        return MATH[node.name.text];
      if (ts.isPropertyAccessExpression(node) && ts.isIdentifier(node.expression) &&
          symbol(node.expression)?.declarations?.[0]?.getSourceFile().isDeclarationFile) {
        const methods = STANDARD[node.expression.text];
        if (methods && node.name.text in methods) return methods[node.name.text];
      }
      return null;
    }
    expr(node) {
      if (!node) return this.undef();
      if (node.questionDotToken) fail(node, "optional chaining is unsupported");
      const built = this.builtin(node);
      if (built === 29) fail(node, "call service directly with a literal name");
      if (built !== null) return this.temp("BUILTIN", built);
      if (ts.isTypeOfExpression(node))
        return this.temp("CALL",this.temp("BUILTIN",19),this.expr(node.expression));
      if (
        ts.isParenthesizedExpression(node) ||
        ts.isAsExpression(node) ||
        ts.isNonNullExpression(node) ||
        ts.isSatisfiesExpression(node)
      )
        return this.expr(node.expression);
      if (ts.isNumericLiteral(node)) return this.num(Number(node.text));
      if (ts.isStringLiteral(node) || ts.isNoSubstitutionTemplateLiteral(node))
        return this.str(node.text);
      if (
        node.kind === ts.SyntaxKind.TrueKeyword ||
        node.kind === ts.SyntaxKind.FalseKeyword
      )
        return this.temp(
          "BOOLEAN",
          node.kind === ts.SyntaxKind.TrueKeyword ? 1 : 0,
        );
      if (node.kind === ts.SyntaxKind.NullKeyword) return this.temp("NULL");
      if (ts.isIdentifier(node)) {
        if (node.text === "undefined" && !symbol(node)?.valueDeclaration)
          return this.undef();
        if (
          node.text === "NaN" &&
          symbol(node)?.declarations?.[0]?.getSourceFile().isDeclarationFile
        )
          return this.num(NaN);
        if (
          node.text === "Infinity" &&
          symbol(node)?.declarations?.[0]?.getSourceFile().isDeclarationFile
        )
          return this.num(Infinity);
        return this.read(symbol(node), node);
      }
      if (ts.isArrowFunction(node) || ts.isFunctionExpression(node))
        return this.closure(node, "<lambda>");
      if (ts.isArrayLiteralExpression(node)) {
        if (
          node.elements.some(
            (e) => ts.isSpreadElement(e) || ts.isOmittedExpression(e),
          )
        )
          fail(node, "sparse arrays and array spreads are unsupported");
        return this.temp("ARRAY", ...node.elements.map((e) => this.expr(e)));
      }
      if (ts.isObjectLiteralExpression(node)) {
        const args = [];
        for (const p of node.properties) {
          if (ts.isPropertyAssignment(p)) {
            if (ts.isComputedPropertyName(p.name))
              fail(p, "computed object keys are unsupported");
            args.push(string(p.name.text), this.expr(p.initializer));
          } else if (ts.isShorthandPropertyAssignment(p))
            args.push(
              string((p.name as ts.Identifier).text),
              this.read(checker.getShorthandAssignmentValueSymbol(p), p),
            );
          else fail(p, "object spreads and methods are unsupported");
        }
        return this.temp("OBJECT", ...args);
      }
      if (ts.isPropertyAccessExpression(node))
        return this.temp(
          "GET",
          this.expr(node.expression),
          this.str(node.name.text),
        );
      if (ts.isElementAccessExpression(node))
        return this.temp(
          "GET",
          this.expr(node.expression),
          this.expr(node.argumentExpression),
        );
      if (ts.isCallExpression(node)) {
        if (node.questionDotToken) fail(node, "optional calls are unsupported");
        if (node.arguments.some(ts.isSpreadElement))
          fail(node, "spread arguments are unsupported");
        const id = this.builtin(node.expression);
        if (id === 29) {
          const name = node.arguments[0];
          if (node.arguments.length !== 1 || !ts.isStringLiteral(name) ||
              !/^[a-z][a-z0-9-]{0,62}$/.test(name.text))
            fail(node, "service requires a literal name (lowercase letters, digits and hyphens)");
          return this.temp("SERVICE", string(name.text));
        }
        if (id !== null && id >= 15 && id <= 21 &&
            node.arguments.length !== (id === 18 ? 0 : 1))
          fail(node,"unsupported arguments for this standard function");
        if (
          id === null &&
          ts.isPropertyAccessExpression(node.expression) &&
          [1, 3, 4].includes(
            kind(checker.getTypeAtLocation(node.expression.expression)),
          )
        ) {
          const method = node.expression.name.text;
          const receiver=kind(checker.getTypeAtLocation(node.expression.expression));
          const allowed=receiver===4?["push","map"]:receiver===1?["toString"]:["toString","charAt","charCodeAt","slice","indexOf","includes"];
          if(!allowed.includes(method))fail(node,`unsupported method ${method}`);
          if((method==="toString" && node.arguments.length) || (method==="map" && node.arguments.length!==1))fail(node,`unsupported arguments for ${method}`);
          return this.temp(
            "METHOD",
            this.expr(node.expression.expression),
            string(method),
            ...node.arguments.map((a) => this.expr(a)),
          );
        }
        const fn = this.expr(node.expression),
          args = node.arguments.map((a) => this.expr(a));
        if (id === null) {
          const sig = checker.getResolvedSignature(node);
          for (let i = args.length; i < (sig?.parameters.length ?? 0); i++)
            args.push(this.undef());
        }
        return this.temp("CALL", fn, ...args);
      }
      if (ts.isBinaryExpression(node)) {
        const op = node.operatorToken.getText();
        if (op === "=" || ["+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", ">>>="].includes(op)) {
          const ref = this.reference(node.left);
          const left = op === "=" ? null : this.readReference(ref);
          const right = this.expr(node.right);
          const value =
            op === "="
              ? right
              : this.temp("BINARY", BINARY[op.slice(0,-1)], left, right);
          this.writeReference(ref, value);
          return value;
        }
        if (op === "&&" || op === "||" || op === "??") {
          const left = this.expr(node.left),
            out = this.temp("MOVE", left);
          let test = left;
          if (op === "||") test = this.temp("UNARY", 0, left);
          if (op === "??") {
            const a = this.temp("BINARY", 6, left, this.temp("NULL")),
              b = this.temp("BINARY", 6, left, this.undef());
            test = this.temp("MOVE", a);
            const skip = this.emit("BRANCH", a, 0);
            const done = this.emit("JUMP", 0);
            this.code[skip][2] = this.code.length;
            this.emit("MOVE", test, b);
            this.code[done][1] = this.code.length;
          }
          const skip = this.emit("BRANCH", test, 0);
          this.emit("MOVE", out, this.expr(node.right));
          this.code[skip][2] = this.code.length;
          return out;
        }
        if (!(op in BINARY))
          fail(
            node,
            `unsupported operator ${op}; use strict equality and explicit numeric operations`,
          );
        return this.temp(
          "BINARY",
          BINARY[op],
          this.expr(node.left),
          this.expr(node.right),
        );
      }
      if (
        ts.isPrefixUnaryExpression(node) ||
        ts.isPostfixUnaryExpression(node)
      ) {
        if (
          node.operator === ts.SyntaxKind.PlusPlusToken ||
          node.operator === ts.SyntaxKind.MinusMinusToken
        ) {
          const ref = this.reference(node.operand);
          const before = this.readReference(ref);
          const next = this.temp(
            "BINARY",
            node.operator === ts.SyntaxKind.PlusPlusToken ? 0 : 1,
            before,
            this.num(1),
          );
          this.writeReference(ref, next);
          return ts.isPostfixUnaryExpression(node) ? before : next;
        }
        const id =
          node.operator === ts.SyntaxKind.ExclamationToken
            ? 0
            : node.operator === ts.SyntaxKind.MinusToken
              ? 1
              : node.operator === ts.SyntaxKind.PlusToken
                ? 2
                : node.operator === ts.SyntaxKind.TildeToken
                  ? 3
                : -1;
        if (id < 0) fail(node, "unsupported unary operator");
        return this.temp("UNARY", id, this.expr(node.operand));
      }
      if (ts.isConditionalExpression(node)) {
        const test = this.expr(node.condition),
          skip = this.emit("BRANCH", test, 0),
          out = this.reg();
        this.emit("MOVE", out, this.expr(node.whenTrue));
        const done = this.emit("JUMP", 0);
        this.code[skip][2] = this.code.length;
        this.emit("MOVE", out, this.expr(node.whenFalse));
        this.code[done][1] = this.code.length;
        return out;
      }
      if (ts.isTemplateExpression(node)) {
        let out = this.str(node.head.text);
        for (const span of node.templateSpans) {
          out = this.temp("BINARY", 0, out, this.expr(span.expression));
          out = this.temp("BINARY", 0, out, this.str(span.literal.text));
        }
        return out;
      }
      if (ts.isJsxElement(node) || ts.isJsxSelfClosingElement(node))
        return this.jsx(node);
      fail(
        node,
        `unsupported TypeScript construct: ${ts.SyntaxKind[node.kind]}`,
      );
    }
    jsx(node) {
      const opening = ts.isJsxElement(node) ? node.openingElement : node;
      const tag = opening.tagName.getText();
      const intrinsic = /^[a-z]/.test(tag);
      if (
        intrinsic &&
        tag !== "window" &&
        (!tags.has(tag) || tags.get(tag) === "ELEM_EACH")
      )
        fail(
          opening,
          `unsupported JSX element ${tag}; use array.map for repeated children`,
        );
      const props = [];
      for (const a of opening.attributes.properties) {
        if (ts.isJsxSpreadAttribute(a)) fail(a, "JSX spreads are unsupported");
        const key = a.name.getText() === "htmlFor" ? "for" : a.name.getText();
        if (intrinsic && key.startsWith("on") && !["onClick", "onKeyDown", "onInput", "onChange", "onCancel", "onPointerDown", "onPointerMove", "onPointerUp", "onPointerCancel"].includes(key))
          fail(a, `unsupported UI event ${key}`);
        if (intrinsic && key === "onChange" && tag !== "select") fail(a,"onChange is currently supported on select controls");
        if (intrinsic && key === "onCancel" && tag !== "dialog") fail(a,"onCancel is supported on dialog controls");
        let value;
        if (!a.initializer) value = this.temp("BOOLEAN", 1);
        else if (ts.isStringLiteral(a.initializer))
          value = this.str(a.initializer.text);
        else if (
          ts.isJsxExpression(a.initializer) &&
          a.initializer.expression
        ) {
          const e = a.initializer.expression;
          if (
            intrinsic &&
            (key === "onClick" || key === "onKeyDown" || key === "onCancel" || key.startsWith("onPointer")) &&
            checker
              .getTypeAtLocation(e)
              .getCallSignatures()
              .some((sig) => sig.parameters.length > (key === "onCancel" ? 0 : 1))
          )
            fail(e, `${key} handler has too many arguments`);
          if (intrinsic && (key === "onInput" || key === "onChange") &&
              checker.getTypeAtLocation(e).getCallSignatures()
                .some(sig => sig.parameters.length !== 1))
            fail(e, `${key} handlers must take one string argument`);
          value =
            intrinsic && !key.startsWith("on") ? this.thunk(e) : this.expr(e);
        } else fail(a, "unsupported JSX attribute");
        props.push(string(key), value);
      }
      const children = [];
      if (ts.isJsxElement(node))
        for (const child of node.children) {
          if (ts.isJsxText(child)) {
            const lines = child.text.replaceAll("\r", "").split("\n");
            const text = lines
              .map((line, i) => {
                if (i) line = line.replace(/^\s+/, "");
                if (i < lines.length - 1) line = line.replace(/\s+$/, "");
                return line;
              })
              .filter(Boolean)
              .join(" ");
            if (text) children.push(this.str(text));
          } else if (ts.isJsxExpression(child)) {
            if (child.expression) children.push(this.thunk(child.expression));
          } else children.push(this.expr(child));
        }
      const kids = this.temp("ARRAY", ...children);
      if (!intrinsic) {
        props.push(string("children"), kids);
        return this.temp(
          "CALL",
          this.expr(opening.tagName),
          ...(checker.getTypeAtLocation(opening.tagName).getCallSignatures()[0]
            ?.parameters.length
            ? [this.temp("OBJECT", ...props)]
            : []),
        );
      }
      return this.temp(
        "CALL",
        this.temp("BUILTIN", 4),
        this.str(tag),
        this.temp("OBJECT", ...props),
        kids,
      );
    }
    reference(node) {
      if (ts.isParenthesizedExpression(node))
        return this.reference(node.expression);
      if (ts.isIdentifier(node)) return { sym: symbol(node), node };
      if (
        ts.isPropertyAccessExpression(node) ||
        ts.isElementAccessExpression(node)
      ) {
        if (
          checker.isArrayType(checker.getTypeAtLocation(node.expression)) &&
          ts.isPropertyAccessExpression(node) &&
          node.name.text === "length"
        )
          fail(node, "assigning array length is unsupported");
        return {
          object: this.expr(node.expression),
          key: ts.isPropertyAccessExpression(node)
            ? this.str(node.name.text)
            : this.expr(node.argumentExpression),
        };
      }
      fail(node, "unsupported assignment target");
    }
    readReference(ref) {
      return ref.sym
        ? this.read(ref.sym, ref.node)
        : this.temp("GET", ref.object, ref.key);
    }
    writeReference(ref, value) {
      if (ref.sym) this.write(ref.sym, value, ref.node);
      else this.emit("SET", ref.object, ref.key, value);
    }
    block(statements, global = false) {
      for (const stmt of statements) {
        if (ts.isFunctionDeclaration(stmt) && stmt.name) {
          if (!global)
            this.emit("LOCAL_NEW", this.local(symbol(stmt.name)), this.undef());
        }
        if (!global && ts.isVariableStatement(stmt))
          for (const d of stmt.declarationList.declarations)
            declareNames(d.name, (n) =>
              this.emit("LOCAL_NEW", this.local(symbol(n)), this.undef()),
            );
      }
      for (const stmt of statements)
        if (ts.isFunctionDeclaration(stmt)) {
          const value = this.closure(stmt, stmt.name?.text ?? "<default>");
          if (stmt.name) this.write(symbol(stmt.name), value, stmt.name);
          else {
            const exp = this.module.exports.find(
              (e) => strings[e.name] === "default",
            );
            if (!global || !exp)
              fail(
                stmt,
                "anonymous function declarations require a default export",
              );
            this.emit("GLOBAL_SET", this.module.index, exp.slot, value);
          }
        }
      for (const stmt of statements)
        if (!ts.isFunctionDeclaration(stmt)) this.stmt(stmt, global);
    }
    stmt(node, global = false) {
      if (ts.isBlock(node)) {
        this.block(node.statements);
        return;
      }
      if (ts.isVariableStatement(node)) {
        if (!(node.declarationList.flags & ts.NodeFlags.BlockScoped))
          fail(node, "use const or let; var is unsupported");
        for (const d of node.declarationList.declarations) {
          const value = this.expr(d.initializer);
          this.bind(d.name, value, global);
        }
        return;
      }
      if (ts.isExpressionStatement(node)) {
        this.expr(node.expression);
        return;
      }
      if (ts.isReturnStatement(node)) {
        this.emit("RETURN", this.expr(node.expression));
        return;
      }
      if (ts.isIfStatement(node)) {
        const test = this.expr(node.expression),
          skip = this.emit("BRANCH", test, 0);
        this.stmt(node.thenStatement);
        if (node.elseStatement) {
          const end = this.emit("JUMP", 0);
          this.code[skip][2] = this.code.length;
          this.stmt(node.elseStatement);
          this.code[end][1] = this.code.length;
        } else this.code[skip][2] = this.code.length;
        return;
      }
      if (ts.isWhileStatement(node)) {
        const loop = {breaks:[],continues:[]};
        this.loops.push(loop);
        const start = this.code.length,
          test = this.expr(node.expression),
          skip = this.emit("BRANCH", test, 0);
        this.stmt(node.statement);
        this.emit("JUMP", start);
        this.code[skip][2] = this.code.length;
        this.loops.pop();
        for (const jump of loop.breaks) this.code[jump][1] = this.code.length;
        for (const jump of loop.continues) this.code[jump][1] = start;
        return;
      }
      if (ts.isForStatement(node)) {
        const loop = {breaks:[],continues:[]};
        this.loops.push(loop);
        if (node.initializer) {
          if (ts.isVariableDeclarationList(node.initializer)) {
            if (!(node.initializer.flags & ts.NodeFlags.BlockScoped))
              fail(node, "use const or let; var is unsupported");
            for (const d of node.initializer.declarations)
              this.bind(d.name, this.expr(d.initializer), false);
          } else this.expr(node.initializer);
        }
        const start = this.code.length,
          skip = node.condition
            ? this.emit("BRANCH", this.expr(node.condition), 0)
            : null;
        this.stmt(node.statement);
        const step = this.code.length;
        if (node.initializer && ts.isVariableDeclarationList(node.initializer))
          for (const d of node.initializer.declarations)
            declareNames(d.name, (n) => {
              const slot = this.local(symbol(n));
              this.emit("LOCAL_NEW", slot, this.temp("LOCAL_GET", slot));
            });
        if (node.incrementor) this.expr(node.incrementor);
        this.emit("JUMP", start);
        if (skip !== null) this.code[skip][2] = this.code.length;
        this.loops.pop();
        for (const jump of loop.breaks) this.code[jump][1] = this.code.length;
        for (const jump of loop.continues) this.code[jump][1] = step;
        return;
      }
      if (ts.isBreakStatement(node) || ts.isContinueStatement(node)) {
        if (node.label) fail(node,"labelled loop control is unsupported");
        const loop = this.loops[this.loops.length-1];
        if (!loop) fail(node,"loop control requires a loop");
        (ts.isBreakStatement(node) ? loop.breaks : loop.continues).push(this.emit("JUMP",0));
        return;
      }
      if (ts.isExportAssignment(node)) {
        const exp = this.module.exports.find(
          (e) => strings[e.name] === "default",
        );
        if (!exp) fail(node, "default export has no value");
        this.emit(
          "GLOBAL_SET",
          this.module.index,
          exp.slot,
          this.expr(node.expression),
        );
        return;
      }
      if (ts.isImportDeclaration(node)) {
        const name = (node.moduleSpecifier as ts.StringLiteral).text;
        if (/\.(png|webp)$/.test(name)) {
          const file = path.resolve(path.dirname(node.getSourceFile().fileName),name);
          let index = resourceFiles.get(file);
          if (index === undefined) {
            index = resources.length;resourceFiles.set(file,index);
            resources.push({mime:name.endsWith(".png") ? "image/png" : "image/webp",bytes:fs.readFileSync(file)});
          }
          this.write(symbol(node.importClause.name),this.temp("RESOURCE",index),node);
          return;
        }
        if (name.endsWith(".css") || name.endsWith(".txt")) {
          const value = this.str(fs.readFileSync(path.resolve(path.dirname(node.getSourceFile().fileName), name), "utf8"));
          if (name.endsWith(".css")) this.temp("CALL", this.temp("BUILTIN", 14), value);
          else this.write(symbol(node.importClause.name), value, node);
        }
        return;
      }
      if (
        ts.isInterfaceDeclaration(node) ||
        ts.isTypeAliasDeclaration(node) ||
        ts.isEmptyStatement(node) ||
        ts.isExportDeclaration(node)
      )
        return;
      fail(node, `unsupported statement: ${ts.SyntaxKind[node.kind]}`);
    }
    finish() {
      this.emit("RETURN", this.undef());
      this.fn.captures = this.captures.size;
      this.fn.locals = this.nextLocal;
      this.fn.registers = this.registers;
    }
  }
  for (const module of modules) {
    if (!module.source) continue;
    const f = new FunctionCompiler(module, module.source, null, "<init>");
    module.init = f.index;
    f.block(module.source.statements, true);
    f.finish();
  }
  const find = (name) =>
    main.exports.find((e) => strings[e.name] === name)?.slot ?? -1;
  const rootExports = checker.getExportsOfModule(
    checker.getSymbolAtLocation(main.source),
  );
  const exportType = (name) => {
    let sym = rootExports.find((s) => s.name === name);
    if (!sym) return null;
    if (sym.flags & ts.SymbolFlags.Alias) sym = checker.getAliasedSymbol(sym);
    return checker.getTypeOfSymbolAtLocation(
      sym,
      sym.valueDeclaration ?? main.source,
    );
  };
  const mainType = exportType("main"),
    defaultType = exportType("default");
  if (
    mainType &&
    (mainType.getCallSignatures().length !== 1 ||
      mainType.getCallSignatures()[0].parameters.length)
  )
    fail(main.source, "main must be a function taking no arguments");
  const view =
    defaultType?.getProperty("__ziranElement") ||
    defaultType
      ?.getCallSignatures()
      .some((sig) =>
        checker.getReturnTypeOfSignature(sig).getProperty("__ziranElement"),
      );
  if (
    view &&
    defaultType.getCallSignatures().some((sig) => sig.parameters.length)
  )
    fail(main.source, "default UI entry must take no arguments");
  if (view && mainType)
    fail(
      main.source,
      "choose a main function or a default UI export for the entry module",
    );
  return {
    strings,
    resources,
    modules: modules.map(({ source, index, dependencies, ...m }) => m),
    functions,
    root: main.index,
    entry: find("main"),
    view: view ? find("default") : -1,
  };
}
