import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { createRequire } from "node:module";

process.env.NODE_ENV = "production";
const require = createRequire(import.meta.url);
const root = path.resolve(import.meta.dirname, "../../..");
const manifest = JSON.parse(fs.readFileSync(path.join(root, "package.json"), "utf8"));

for (const suite of ["react", "mui"]) {
  const react = suite === "react";
  const name = react ? "react" : "@mui/material";
  const file = react ? "cjs/react.production.js" : "index.mjs";
  const version = require(`${name}/package.json`).version;
  if (version !== manifest.devDependencies[name]) {
    throw Error(`Install the locked ${name} before refreshing coverage`);
  }
  const source = fs.readFileSync(path.join(root, "node_modules", name, file), "utf8");
  const url = `https://cdn.jsdelivr.net/npm/${name}@${version}/${file}`;
  const upstream = react ? require("react") : await import("@mui/material");
  const components = new Set(
    [...source.matchAll(/^export \{ default as ([A-Z]\w*) \} from /gm)].map(
      (match) => match[1]
    )
  );
  const features = [];
  for (const id of Object.keys(upstream).sort()) {
    if (id.startsWith("__")) {
      continue;
    }
    const category =
      components.has(id) && !id.startsWith("Unstable_")
        ? "Components"
        : /^use[A-Z]/.test(id)
          ? "Hooks"
          : /^[A-Z]/.test(id)
            ? "Components and namespaces"
            : "APIs";
    features.push({ id, name: id, url, category });
    if (react && ["Children", "Component", "PureComponent"].includes(id)) {
      const target = upstream[id].prototype ?? upstream[id];
      for (const key of Object.keys(target).sort()) {
        if (key === "constructor" || key.startsWith("isReact")) {
          continue;
        }
        const name = `${id}.${key}`;
        features.push({ id: name, name, url, category: "Members" });
      }
    }
  }
  if (!features.length || new Set(features.map((x) => x.id)).size !== features.length) {
    throw Error(`Unexpected ${name} entry format`);
  }
  const inventory = {
    $schema: "../inventory.schema.json",
    suite,
    sources: [
      {
        name: `${name} ${file}`,
        version,
        url,
        sha256: createHash("sha256").update(source).digest("hex"),
        license: "MIT"
      }
    ],
    features,
    excluded: []
  };
  fs.writeFileSync(
    path.join(import.meta.dirname, "..", suite, "inventory.json"),
    JSON.stringify(inventory, null, 2) + "\n"
  );
  console.log(`${name} ${version}: ${features.length} inventory entries`);
}
