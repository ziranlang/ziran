import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

/** Cache final browser hosts independently of the app's changing ZX image. */
export function hostCache(
  root: string,
  output: string,
  identity: unknown,
  sources: string[],
  includes: string[],
  assets?: string,
  inputs?: Set<string>
) {
  const slot = createHash("sha256").update(JSON.stringify(identity)).digest("hex");
  const directory = path.join(
    process.env.XDG_CACHE_HOME || path.join(os.homedir(), ".cache"),
    "ziran/web-hosts",
    slot
  );
  const hash = createHash("sha256");
  hash.update(JSON.stringify(identity));
  const files = new Set(sources);
  function collect(directory: string, resources = false) {
    inputs?.add(directory);
    for (const item of fs.readdirSync(directory, { withFileTypes: true })) {
      if (!resources && [".git", "node_modules", "build"].includes(item.name)) {
        continue;
      }
      const file = path.join(directory, item.name);
      if (item.isDirectory()) {
        collect(file, resources);
      } else if (
        (resources || /\.(h|inc|def)$/.test(item.name)) &&
        (item.isFile() || (item.isSymbolicLink() && fs.statSync(file).isFile()))
      ) {
        files.add(file);
      }
    }
  }
  collect(path.join(root, "src"));
  for (const directory of new Set(includes)) {
    collect(directory);
  }
  if (assets) {
    collect(assets, true);
  }
  for (const file of [...files].sort()) {
    inputs?.add(file);
    hash.update(file).update("\0").update(fs.readFileSync(file)).update("\0");
  }
  const digest = hash.digest("hex");
  // The SDK has many unrelated headers. Keep the search directories (so
  // adding a shadowing header invalidates the host) and the files Clang read.
  // Explicit sources, including embedded files, are always dependencies.
  function trackHeaders(used?: string[]) {
    if (!inputs || !used) {
      return;
    }
    const required = new Set([...sources, ...used]);
    for (const file of files) {
      if (!required.has(file)) {
        inputs.delete(file);
      }
    }
  }
  const manifest = path.join(directory, "host.json");
  return {
    restore() {
      if (!fs.existsSync(manifest)) {
        return false;
      }
      const saved = JSON.parse(fs.readFileSync(manifest, "utf8"));
      if (saved.digest !== digest) {
        return false;
      }
      trackHeaders(saved.used);
      for (const name of saved.files) {
        fs.copyFileSync(path.join(directory, name), path.join(output, name));
      }
      return true;
    },
    save(names: string[], dependencies?: string) {
      let used: string[] | undefined;
      if (dependencies) {
        const rules = dependencies
          .replace(/\\\r?\n/g, " ")
          .trim()
          .split(/\r?\n/);
        const paths = rules.flatMap((line) => {
          if (!line.startsWith("zx: ")) {
            throw Error("Invalid native dependency list");
          }
          return (line.slice(4).match(/(?:\\.|[^\s\\])+/g) ?? []).map((file) =>
            path.resolve(file.replace(/\\(.)/g, "$1").replaceAll("$$", "$"))
          );
        });
        const included = new Set(paths);
        used = [...files].filter((file) => included.has(file));
        trackHeaders(used);
      }
      fs.mkdirSync(path.dirname(directory), { recursive: true });
      const staging = fs.mkdtempSync(directory + "-");
      try {
        const files = names.filter((name) => fs.existsSync(path.join(output, name)));
        for (const name of files) {
          fs.copyFileSync(path.join(output, name), path.join(staging, name));
        }
        fs.writeFileSync(
          path.join(staging, "host.json"),
          JSON.stringify({ digest, files, used })
        );
        fs.rmSync(directory, { recursive: true, force: true });
        fs.renameSync(staging, directory);
      } finally {
        fs.rmSync(staging, { recursive: true, force: true });
      }
    }
  };
}
