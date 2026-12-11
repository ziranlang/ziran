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
      } else if (item.isFile() && (resources || /\.(h|inc|def)$/.test(item.name))) {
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
      for (const name of saved.files) {
        fs.copyFileSync(path.join(directory, name), path.join(output, name));
      }
      return true;
    },
    save(names: string[]) {
      fs.mkdirSync(path.dirname(directory), { recursive: true });
      const staging = fs.mkdtempSync(directory + "-");
      try {
        const files = names.filter((name) => fs.existsSync(path.join(output, name)));
        for (const name of files) {
          fs.copyFileSync(path.join(output, name), path.join(staging, name));
        }
        fs.writeFileSync(
          path.join(staging, "host.json"),
          JSON.stringify({ digest, files })
        );
        fs.rmSync(directory, { recursive: true, force: true });
        fs.renameSync(staging, directory);
      } finally {
        fs.rmSync(staging, { recursive: true, force: true });
      }
    }
  };
}
