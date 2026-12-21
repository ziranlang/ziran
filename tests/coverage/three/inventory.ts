import fs from "node:fs";
import { createHash } from "node:crypto";
import { fileURLToPath } from "node:url";
import path from "node:path";
import ts from "typescript";
import * as reference from "three";

const version = "0.180.0";
const entry = fileURLToPath(import.meta.resolve("three"));
const directory = path.dirname(entry);
const base = `https://cdn.jsdelivr.net/npm/three@${version}/build/`;

function category(name: string, value: unknown) {
  if (typeof value === "number" || typeof value === "string") {
    return "Constants";
  }
  if (name.endsWith("Geometry")) {
    return "Geometries";
  }
  if (name.endsWith("Material")) {
    return "Materials";
  }
  if (name.endsWith("Light") || name.endsWith("Shadow")) {
    return "Lights and shadows";
  }
  if (name.endsWith("Texture")) {
    return "Textures";
  }
  if (name.endsWith("Camera")) {
    return "Cameras";
  }
  if (name.endsWith("Loader")) {
    return "Loaders";
  }
  if (name.endsWith("Helper")) {
    return "Helpers";
  }
  if (name.endsWith("Curve") || /^(Path|Shape|ShapePath)$/.test(name)) {
    return "Curves and paths";
  }
  if (
    /^(Vector|Matrix|Color|Euler|Quaternion|MathUtils|Ray|Plane|Frustum|Box[23])/.test(
      name
    )
  ) {
    return "Math";
  }
  if (
    typeof value === "function" &&
    (value as any).prototype instanceof reference.Object3D
  ) {
    return "Scene objects";
  }
  return "Other exports";
}

function members(owner: string, value: unknown) {
  if (!value || (typeof value !== "function" && typeof value !== "object")) {
    return [];
  }
  const rows = [];
  for (const target of [value, typeof value === "function" ? value.prototype : null]) {
    if (!target) {
      continue;
    }
    for (const key of Object.getOwnPropertyNames(target).sort()) {
      if (
        key.startsWith("_") ||
        key === "constructor" ||
        (typeof target === "function" &&
          ["name", "length", "prototype", "caller", "arguments"].includes(key))
      ) {
        continue;
      }
      const name = `${owner}${target === value ? "" : ".prototype"}.${key}`;
      rows.push({
        id: name,
        name,
        category: target === value ? "Static members" : "Prototype members",
        url: base + "three.module.js"
      });
    }
  }
  // Read constructor assignments without creating a renderer or requiring a DOM.
  if (typeof value === "function" && value.prototype) {
    const source = ts.createSourceFile(
      "class.js",
      `(${value.toString()})`,
      ts.ScriptTarget.Latest
    );
    const fields = new Set<string>();
    function visit(node: ts.Node) {
      if (
        ts.isBinaryExpression(node) &&
        node.operatorToken.kind === ts.SyntaxKind.EqualsToken &&
        ts.isPropertyAccessExpression(node.left) &&
        node.left.expression.kind === ts.SyntaxKind.ThisKeyword
      ) {
        fields.add(node.left.name.text);
      }
      if (
        ts.isCallExpression(node) &&
        ts.isPropertyAccessExpression(node.expression) &&
        node.arguments[0]?.kind === ts.SyntaxKind.ThisKeyword
      ) {
        const key = node.arguments[1];
        if (
          node.expression.name.text === "defineProperty" &&
          key &&
          ts.isStringLiteral(key)
        ) {
          fields.add(key.text);
        }
        if (
          node.expression.name.text === "defineProperties" &&
          key &&
          ts.isObjectLiteralExpression(key)
        ) {
          for (const field of key.properties) {
            if (
              field.name &&
              (ts.isIdentifier(field.name) || ts.isStringLiteral(field.name))
            ) {
              fields.add(field.name.text);
            }
          }
        }
      }
      if (
        !ts.isClassExpression(node) &&
        !ts.isClassDeclaration(node) &&
        !ts.isFunctionExpression(node) &&
        !ts.isFunctionDeclaration(node)
      ) {
        ts.forEachChild(node, visit);
      }
    }
    const statement = source.statements[0];
    if (
      statement &&
      ts.isExpressionStatement(statement) &&
      ts.isParenthesizedExpression(statement.expression)
    ) {
      const body = statement.expression.expression;
      if (ts.isClassExpression(body)) {
        for (const member of body.members) {
          if (ts.isConstructorDeclaration(member)) {
            visit(member);
          }
        }
      }
    }
    for (const key of [...fields].sort()) {
      if (
        key.startsWith("_") ||
        key.startsWith("#") ||
        Object.hasOwn(value.prototype, key)
      ) {
        continue;
      }
      const name = `${owner}.instance.${key}`;
      rows.push({
        id: name,
        name,
        category: "Instance fields",
        url: base + "three.module.js"
      });
    }
  }
  return rows;
}

export function inventory() {
  if (reference.REVISION !== "180") {
    throw Error("The Three.js reference revision changed");
  }
  return {
    $schema: "../inventory.schema.json",
    suite: "three",
    sources: ["three.module.js", "three.core.js"].map((file) => ({
      name: `three ${file}`,
      version,
      url: base + file,
      sha256: createHash("sha256")
        .update(fs.readFileSync(path.join(directory, file)))
        .digest("hex"),
      license: "MIT"
    })),
    features: Object.entries(reference).flatMap(([name, value]) => [
      {
        id: name,
        name,
        category: category(name, value),
        url: base + "three.module.js"
      },
      ...members(name, value)
    ]),
    excluded: []
  };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  fs.writeFileSync(
    new URL("inventory.json", import.meta.url),
    JSON.stringify(inventory(), null, 2) + "\n"
  );
}
