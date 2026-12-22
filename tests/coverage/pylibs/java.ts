import path from "node:path";
import ts from "typescript";
import type { Probe } from "./cases.ts";

// The C expressions are the existing language-neutral ZX value recipe. Render
// that recipe as Java operations; never compile its test bodies into a binding.
// Only literal module exports and generic value operations enter the C bridge.
export function buildJavaDriver(
  root: string,
  mods: Record<string, string>,
  probes: Probe[],
  httpBase?: string
): { source: string; imports: string; bindings: string } {
  const symbols = new Map<string, { file: string; name: string }>();
  const array = (items: string[]) => `new Object[] { ${items.join(", ")} }`;
  let current = "";
  const fail = (message: string): never => {
    throw Error(`Java probe ${current}: ${message}`);
  };

  function parse(code: string): ts.SourceFile {
    // C permits adjacent string literals, including HTTP_BASE "/path".
    // Use tokens so quotes and escapes inside literals remain untouched.
    const scan = ts.createScanner(ts.ScriptTarget.Latest, true);
    scan.setText(code);
    let normalized = "",
      previous: ts.SyntaxKind | undefined,
      offset = 0;
    let previousText = "",
      beforePreviousText = "";
    for (
      let token = scan.scan();
      token !== ts.SyntaxKind.EndOfFileToken;
      token = scan.scan()
    ) {
      if (
        token === ts.SyntaxKind.StringLiteral &&
        (previous === ts.SyntaxKind.StringLiteral || previousText === "HTTP_BASE")
      ) {
        normalized += code.slice(offset, scan.getTokenPos()) + " + ";
        offset = scan.getTokenPos();
      }
      // Module export names can be C/JavaScript keywords, e.g. np(delete).
      if (previousText === "(" && Object.hasOwn(mods, beforePreviousText)) {
        normalized +=
          code.slice(offset, scan.getTokenPos()) + "__export_" + scan.getTokenText();
        offset = scan.getTextPos();
      }
      previous = token;
      beforePreviousText = previousText;
      previousText = scan.getTokenText();
    }
    normalized += code.slice(offset);
    const source = ts.createSourceFile(
      "recipe.ts",
      normalized,
      ts.ScriptTarget.Latest,
      true
    );
    const diagnostics = (
      source as ts.SourceFile & { parseDiagnostics: ts.Diagnostic[] }
    ).parseDiagnostics;
    if (diagnostics.length) {
      fail(ts.flattenDiagnosticMessageText(diagnostics[0].messageText, " "));
    }
    return source;
  }

  function expression(node: ts.Expression): string {
    if (ts.isParenthesizedExpression(node)) {
      return `(${expression(node.expression)})`;
    }
    if (ts.isStringLiteral(node)) {
      return JSON.stringify(node.text);
    }
    if (ts.isNumericLiteral(node)) {
      // Keep decimal points and exponents: Java uses them to select floating arithmetic.
      // An int literal beyond 32 bits is an error in Java, so write it as a double.
      const text = node.getText();
      return /^\d+$/.test(text) && Number(text) > 0x7fffffff ? `${text}.0` : text;
    }
    if (ts.isIdentifier(node)) {
      if (node.text === "HTTP_BASE" && !httpBase) {
        fail("HTTP_BASE is missing");
      }
      return node.text;
    }
    if (ts.isPrefixUnaryExpression(node)) {
      const op = ts.tokenToString(node.operator);
      if (!["-", "+", "!", "~"].includes(op ?? "")) {
        fail(`unsupported unary operator ${op}`);
      }
      return `(${op}${expression(node.operand)})`;
    }
    if (ts.isBinaryExpression(node)) {
      const op = ts.tokenToString(node.operatorToken.kind);
      if (
        ![
          "+",
          "-",
          "*",
          "/",
          "%",
          "<",
          ">",
          "<=",
          ">=",
          "==",
          "!=",
          "&&",
          "||",
          "&",
          "|",
          "^",
          "="
        ].includes(op ?? "")
      ) {
        fail(`unsupported binary operator ${op}`);
      }
      return `(${expression(node.left)} ${op} ${expression(node.right)})`;
    }
    if (ts.isConditionalExpression(node)) {
      return `(${expression(node.condition)} ? ${expression(node.whenTrue)} : ${expression(node.whenFalse)})`;
    }
    if (!ts.isCallExpression(node) || !ts.isIdentifier(node.expression)) {
      return fail(`unsupported expression ${node.getText()}`);
    }
    const name = node.expression.text;
    const args = [...node.arguments];
    const mod = Object.hasOwn(mods, name) ? mods[name] : undefined;
    if (mod) {
      if (args.length !== 1 || !ts.isIdentifier(args[0])) {
        fail(`expected ${name}(exportName)`);
      }
      const symbol = (args[0] as ts.Identifier).text.replace(/^__export_/, "");
      const key = `${name}_${symbol}`;
      symbols.set(key, { file: mod, name: symbol });
      return `Imports.${key}`;
    }
    const xs = args.map(expression);
    const arity = (count: number) => {
      if (xs.length !== count) {
        fail(`${name} expects ${count} arguments`);
      }
    };
    switch (name) {
      case "zx_call":
        if (!xs.length) {
          fail("zx_call requires a function");
        }
        if (
          ts.isCallExpression(args[0]) &&
          ts.isIdentifier(args[0].expression) &&
          Object.hasOwn(mods, args[0].expression.text)
        ) {
          return `${xs[0]}(${xs.slice(1).join(", ")})`;
        }
        return `Values.call(${xs[0]}, ${array(xs.slice(1))})`;
      case "zx_method":
        if (xs.length < 2) {
          fail("zx_method requires a receiver and key");
        }
        if (!ts.isStringLiteral(args[1]) || !/^[A-Za-z_]\w*$/.test(args[1].text)) {
          fail("expected a literal Java method name");
        }
        return `(${xs[0]}).${(args[1] as ts.StringLiteral).text}(${xs.slice(2).join(", ")})`;
      case "zx_array":
        arity(0);
        return array([]);
      case "zx_list":
        return array(xs);
      case "zx_props":
        if (xs.length % 2) {
          fail("zx_props requires key/value pairs");
        }
        return `Values.record(${array(xs)})`;
      case "zx_null":
        arity(0);
        return "null";
      case "zx":
        arity(1);
        return xs[0];
      case "zx_bool":
        arity(1);
        return `Values.truth(${xs[0]})`;
      default: {
        const operations: Record<string, [string, number]> = {
          zx_get: ["get", 2],
          zx_set: ["set", 3],
          zx_object: ["object", 0],
          zx_truth: ["truth", 1],
          zx_equal: ["equal", 2],
          zx_length: ["length", 1],
          zx_number: ["number", 1],
          zx_text: ["text", 1],
          zxv_protect: ["protect", 1]
        };
        const operation = operations[name];
        if (!operation) {
          fail(`unsupported operation ${name}`);
        }
        arity(operation[1]);
        return `Values.${operation[0]}(${xs.join(", ")})`;
      }
    }
  }

  const source = [
    "import coverage.Values;",
    "import coverage.Imports;",
    "public class Main {"
  ];
  if (httpBase) {
    source.push(`  static final String HTTP_BASE = ${JSON.stringify(httpBase)};`);
  }
  probes.forEach((probe, i) => {
    current = probe.id;
    source.push(`  static void case_${i}() {`);
    for (const setup of probe.cSetup ?? []) {
      const parsed = parse(
        setup.replace(/^\s*(Value|double|int)\s+([A-Za-z_]\w*)\s*=/, "let $2 =")
      );
      for (const stmt of parsed.statements) {
        if (ts.isVariableStatement(stmt)) {
          for (const declaration of stmt.declarationList.declarations) {
            if (!ts.isIdentifier(declaration.name) || !declaration.initializer) {
              fail("expected an initialized local value");
            }
            source.push(
              `    var ${declaration.name.getText()} = ${expression(declaration.initializer!)};`
            );
          }
        } else if (ts.isExpressionStatement(stmt)) {
          source.push(`    ${expression(stmt.expression)};`);
        } else {
          fail(`unsupported setup ${stmt.getText()}`);
        }
      }
    }
    const parsed = parse(probe.c);
    if (
      parsed.statements.length !== 1 ||
      !ts.isExpressionStatement(parsed.statements[0])
    ) {
      fail("expected one result expression");
    }
    const result = expression(
      (parsed.statements[0] as ts.ExpressionStatement).expression
    );
    source.push(`    System.out.println(Values.json(${result}));`, "  }");
  });
  source.push("  public static void main(String[] args) {");
  probes.forEach((_, i) => source.push(`    case_${i}();`));
  source.push("  }", "}");

  const imports = [
    "#include <zx.h>",
    "static void zx_module_init(void) {",
    "  Value api = zx_object();"
  ];
  for (const [key, symbol] of symbols) {
    imports.push(
      `  zx_set(api, ${JSON.stringify(key)}, zx_import(${JSON.stringify(path.join(root, "modules", symbol.file))}, ${JSON.stringify(symbol.name)}));`
    );
  }
  const fields = [...symbols.keys()].map((key) => `${key}: any`).join("; ");
  imports.push(
    `  zxv_type_source(${JSON.stringify(`export declare const Imports: { ${fields} };\n`)});`,
    '  zxv_export("Imports", api);',
    "}"
  );
  return {
    source: source.join("\n") + "\n",
    imports: imports.join("\n") + "\n",
    bindings: "coverage.Values ./java_values.c\ncoverage.Imports ./java_imports.c\n"
  };
}
