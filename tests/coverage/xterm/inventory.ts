import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import ts from "typescript";

const version = "6.0.0";
export const packages = path.resolve(
  import.meta.dirname,
  "../../../node_modules/@xterm"
);

// Take the union. For example, windowsMode is still part of headless while
// selection and decorations are browser APIs. Do not filter by implementation.
export function inventory() {
  const features = new Map<
    string,
    { id: string; name: string; category: string; url: string }
  >();
  const sources = [];
  const flags = new Set<string>();
  for (const name of ["xterm", "headless"]) {
    const pkg = path.join(packages, name);
    const manifest = JSON.parse(
      fs.readFileSync(path.join(pkg, "package.json"), "utf8")
    );
    if (manifest.version !== version) {
      throw Error(`Unexpected @xterm/${name} version`);
    }
    for (const file of [
      manifest.types,
      manifest.main,
      ...(name === "xterm"
        ? ["src/common/data/Charsets.ts", "src/common/InputHandler.ts"]
        : [])
    ]) {
      const bytes = fs.readFileSync(path.join(pkg, file));
      const url = `https://cdn.jsdelivr.net/npm/@xterm/${name}@${version}/${file}`;
      sources.push({
        name: `@xterm/${name} ${file}`,
        version,
        url,
        sha256: createHash("sha256").update(bytes).digest("hex"),
        license: manifest.license
      });
      if (file === manifest.main) {
        continue;
      }
      const source = ts.createSourceFile(
        file,
        bytes.toString(),
        ts.ScriptTarget.Latest,
        true
      );
      function add(category: string, member: string, node: ts.Node) {
        const id = category + "." + member;
        if (!features.has(id)) {
          features.set(id, {
            id,
            name: id,
            category,
            url:
              url +
              "#L" +
              (source.getLineAndCharacterOfPosition(node.getStart()).line + 1)
          });
        }
      }
      function visit(node: ts.Node) {
        if (
          file.endsWith("Charsets.ts") &&
          ts.isBinaryExpression(node) &&
          ts.isElementAccessExpression(node.left) &&
          node.left.expression.getText() === "CHARSETS" &&
          ts.isStringLiteral(node.left.argumentExpression)
        ) {
          flags.add(node.left.argumentExpression.text);
        }
        if (ts.isTypeAliasDeclaration(node) && file === manifest.types) {
          add("Types", node.name.text, node);
        }
        if (ts.isClassDeclaration(node) || ts.isInterfaceDeclaration(node)) {
          if (file === manifest.types) {
            for (const member of node.members) {
              const key = ts.isConstructorDeclaration(member)
                ? "constructor"
                : ts.isCallSignatureDeclaration(member)
                  ? "subscribe"
                  : member.name!.getText();
              add(node.name!.text, key, member);
            }
          }
        }
        if (
          file.endsWith("InputHandler.ts") &&
          ts.isCallExpression(node) &&
          ts.isPropertyAccessExpression(node.expression) &&
          node.expression.expression.getText() === "this._parser"
        ) {
          const method = node.expression.name.text;
          const kind = /^register(Csi|Esc|Osc|Dcs)Handler$/
            .exec(method)?.[1]
            ?.toUpperCase();
          const arg = node.arguments[0];
          if (method === "setExecuteHandler") {
            add("VT", arg.getText(), node);
          }
          if (kind && (ts.isObjectLiteralExpression(arg) || ts.isNumericLiteral(arg))) {
            const selector = ts.isNumericLiteral(arg)
              ? arg.text
              : arg.properties
                  .map((p) => {
                    if (!ts.isPropertyAssignment(p)) {
                      throw Error(p.getText());
                    }
                    return ts.isStringLiteral(p.initializer)
                      ? p.initializer.text
                      : p.initializer.getText();
                  })
                  .join("");
            if (selector.endsWith("flag")) {
              if (!flags.size) {
                throw Error("No upstream character sets");
              }
              for (const flag of flags) {
                add("VT", kind + "." + selector.slice(0, -4) + flag, node);
              }
            } else {
              add("VT", kind + "." + selector, node);
            }
          }
        }
        ts.forEachChild(node, visit);
      }
      visit(source);
    }
  }
  return {
    $schema: "../inventory.schema.json",
    suite: "xterm",
    sources,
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
