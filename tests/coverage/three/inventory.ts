import fs from "node:fs";
import { createHash } from "node:crypto";
import { fileURLToPath } from "node:url";
import path from "node:path";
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
    features: Object.entries(reference).map(([name, value]) => ({
      id: name,
      name,
      category: category(name, value),
      url: base + "three.module.js"
    })),
    excluded: []
  };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  fs.writeFileSync(
    new URL("inventory.json", import.meta.url),
    JSON.stringify(inventory(), null, 2) + "\n"
  );
}
