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
  inputs?: Set<string>,
  compiled: string[] = []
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
  const headers = new Set<string>();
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
        (resources ? files : headers).add(file);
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
  // New headers can shadow an existing include. Keep every candidate name,
  // but only compare contents for the ones Clang actually read.
  hash.update(JSON.stringify([...headers].sort()));
  for (const file of [...files].sort()) {
    inputs?.add(file);
    hash.update(file).update("\0").update(fs.readFileSync(file)).update("\0");
  }
  // An engine with an app's own functions fits only that app. Their files have a
  // new folder in every build, so only names and contents count.
  for (const file of compiled) {
    hash.update(path.basename(file)).update("\0").update(fs.readFileSync(file));
  }
  const digest = hash.digest("hex");
  const before = new Map<string, string>();
  function trackHeaders(dependencies: Record<string, string>) {
    if (inputs) {
      for (const file of Object.keys(dependencies)) {
        inputs.add(file);
      }
    }
  }
  // Builds running at the same time share this folder. Each host arrives and
  // leaves with one rename, so a folder is always complete, but it can be
  // another one, or none, at the next look.
  function unlessCode<T>(codes: string[], action: () => T): T | undefined {
    try {
      return action();
    } catch (error) {
      if (!codes.includes((error as NodeJS.ErrnoException).code ?? "")) {
        throw error;
      }
    }
  }
  const contentHash = (file: string) =>
    createHash("sha256").update(fs.readFileSync(file)).digest("hex");
  function savedHost() {
    return unlessCode(["ENOENT"], () => {
      const file = path.join(directory, "host.json");
      const saved = JSON.parse(fs.readFileSync(file, "utf8"));
      // Sources also include headers next to them, outside the searched
      // directories. Only the compiler knows those.
      const current =
        saved.digest === digest &&
        saved.dependencies &&
        Object.entries(saved.dependencies).every(
          ([file, hash]) => contentHash(file) === hash
        );
      return current ? saved : undefined;
    });
  }
  return {
    restore() {
      const saved = savedHost();
      const copied = unlessCode(["ENOENT"], () => {
        for (const name of saved?.files ?? []) {
          fs.copyFileSync(path.join(directory, name), path.join(output, name));
        }
        return true;
      });
      // A host replaced while it was copied may have mixed two versions.
      if (!saved || !copied || savedHost()?.id !== saved.id) {
        // On a miss the next compile may read a different set. Snapshot now
        // so a concurrent edit cannot label old output with new input hashes.
        for (const file of headers) {
          before.set(file, contentHash(file));
        }
        return false;
      }
      trackHeaders(saved.dependencies);
      return true;
    },
    save(names: string[], dependencies: string, units: string[] = []) {
      const rules = dependencies
        .replace(/\\\r?\n/g, " ")
        .trim()
        .split(/\r?\n/);
      const paths = rules.map((line) => {
        if (!line.startsWith("zx: ")) {
          throw Error("Invalid native dependency list");
        }
        return (line.slice(4).match(/(?:\\.|[^\s\\])+/g) ?? []).map((file) =>
          path.resolve(file.replace(/\\(.)/g, "$1").replaceAll("$$", "$"))
        );
      });
      const reported = new Set(paths.map(([source]) => source));
      for (const unit of units) {
        if (!reported.has(path.resolve(unit))) {
          throw Error(`Missing native dependency rule for ${unit}`);
        }
      }
      const included = new Set(paths.flat());
      // The build removes its generated files; the identity covers them.
      const dependenciesByPath = Object.fromEntries(
        [...included]
          .filter(
            (file) =>
              !files.has(file) &&
              (headers.has(file) || !file.startsWith(path.resolve(output) + path.sep))
          )
          .map((file) => [file, before.get(file) ?? contentHash(file)])
      );
      trackHeaders(dependenciesByPath);
      fs.mkdirSync(path.dirname(directory), { recursive: true });
      const staging = fs.mkdtempSync(directory + "-");
      const older = staging + "-old";
      try {
        const files = names.filter((name) => fs.existsSync(path.join(output, name)));
        for (const name of files) {
          fs.copyFileSync(path.join(output, name), path.join(staging, name));
        }
        fs.writeFileSync(
          path.join(staging, "host.json"),
          JSON.stringify({
            id: path.basename(staging),
            digest,
            files,
            dependencies: dependenciesByPath
          })
        );
        // Move an older host aside. If another build saves one in between,
        // that one stays; this build already has its own files.
        unlessCode(["ENOENT"], () => fs.renameSync(directory, older));
        unlessCode(["ENOTEMPTY", "EEXIST", "EPERM"], () =>
          fs.renameSync(staging, directory)
        );
      } finally {
        fs.rmSync(staging, { recursive: true, force: true });
        fs.rmSync(older, { recursive: true, force: true });
      }
    }
  };
}
