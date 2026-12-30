import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

// One atomic, replaceable version record per executable. Validate it against
// the current toolchain even when the driver reports the same version string.
export function compilerVersion(command: string, identity: string, reusable: boolean) {
  const probe = () => execFileSync(command, ["--version"], { encoding: "utf8" });
  if (!reusable) {
    return probe();
  }
  const directory = path.join(
    process.env.XDG_CACHE_HOME || path.join(os.homedir(), ".cache"),
    "ziran/web-compilers"
  );
  const slot = path.join(directory, createHash("sha256").update(command).digest("hex"));
  const digest = (version: string) =>
    createHash("sha256").update(identity).update(version).digest("hex");
  try {
    const saved = fs.readFileSync(slot, "utf8");
    const version = saved.slice(64);
    if (version && digest(version) === saved.slice(0, 64)) {
      return version;
    }
  } catch (error) {
    if ((error as NodeJS.ErrnoException).code !== "ENOENT") {
      throw error;
    }
  }
  const version = probe();
  fs.mkdirSync(directory, { recursive: true });
  const staging = fs.mkdtempSync(slot + "-");
  try {
    const file = path.join(staging, "version");
    fs.writeFileSync(file, digest(version) + version);
    fs.renameSync(file, slot);
  } finally {
    fs.rmSync(staging, { recursive: true, force: true });
  }
  return version;
}

// Track include search paths separately from assets. Concurrent writes to
// unrelated source files can change a directory's ctime without changing the
// set of headers seen by the compiler. Actual dependencies keep file stamps.
export class IncludeDirectories {
  private snapshots = new Map<string, string>();

  private names(entries: fs.Dirent[]) {
    return JSON.stringify(
      entries
        .flatMap((entry) => {
          if (entry.isDirectory()) {
            return ["d:" + entry.name];
          }
          if (entry.isSymbolicLink()) {
            return ["l:" + entry.name];
          }
          return /\.(h|inc|def)$/.test(entry.name) ? ["f:" + entry.name] : [];
        })
        .sort()
    );
  }

  record(directory: string, entries: fs.Dirent[]) {
    if (!this.snapshots.has(directory)) {
      this.snapshots.set(directory, this.names(entries));
    }
  }

  unchanged(directory: string) {
    const before = this.snapshots.get(directory);
    return (
      before !== undefined &&
      before === this.names(fs.readdirSync(directory, { withFileTypes: true }))
    );
  }
}

// ccache can rewrite prerequisites relative to the compiler's working directory.
// Resolve them before combining batches or moving rules into a reusable cache.
export function dependencyRules(dependencies: string, cwd: string): string[][] {
  const rules = dependencies
    .replace(/\\\r?\n/g, " ")
    .trim()
    .split(/\r?\n/);
  return rules.map((line) => {
    if (!line.startsWith("zx: ")) {
      throw Error("Invalid native dependency list");
    }
    return (line.slice(4).match(/(?:\\.|[^\s\\])+/g) ?? []).map((file) =>
      path.resolve(cwd, file.replace(/\\(.)/g, "$1").replaceAll("$$", "$"))
    );
  });
}

/** Cache final browser hosts independently of the app's changing ZX image. */
export function hostCache(
  root: string | undefined,
  output: string,
  identity: unknown,
  sources: string[],
  includes: string[],
  assets?: string,
  inputs?: Set<string> & { includeDirectories?: IncludeDirectories },
  compiled: string[] = []
) {
  const files = new Set(sources);
  const headers = new Set<string>();
  function collect(directory: string, resources = false, recursive = true) {
    inputs?.add(directory);
    const entries = fs.readdirSync(directory, { withFileTypes: true });
    if (!resources && root && directory.startsWith(path.join(root, "src") + path.sep)) {
      inputs?.includeDirectories?.record(directory, entries);
    }
    for (const item of entries) {
      if (!resources && [".git", "node_modules", "build"].includes(item.name)) {
        continue;
      }
      const file = path.join(directory, item.name);
      if (item.isDirectory()) {
        if (recursive) {
          collect(file, resources);
        }
      } else if (
        (resources || /\.(h|inc|def)$/.test(item.name)) &&
        (item.isFile() || (item.isSymbolicLink() && fs.statSync(file).isFile()))
      ) {
        (resources ? files : headers).add(file);
      }
    }
  }
  if (root) {
    collect(path.join(root, "src"));
  }
  for (const directory of new Set(includes)) {
    collect(directory);
  }
  // A new sibling can override a previously resolved quoted include.
  for (const directory of new Set(
    sources.filter((file) => file.endsWith(".c")).map((file) => path.dirname(file))
  )) {
    collect(directory, false, false);
  }
  if (assets) {
    collect(assets, true);
  }
  // New headers can shadow an existing include. Keep every candidate name,
  // but only compare contents for the ones Clang actually read.
  const candidates = createHash("sha256")
    .update(JSON.stringify([...headers].sort()))
    .digest("hex");
  const before = new Map<string, string>();
  const snapshot = { headers, candidates, before };
  const host = entry(snapshot, output, identity, files, compiled, inputs);
  return { ...host, compileObjects };

  // Clang writes basename.o and basename.d in its working directory. Batch
  // misses in one driver invocation per collision group, preserving link order.
  function compileObjects(
    scratch: string,
    compiler: string,
    tool: unknown,
    flags: string[],
    units: string[],
    dependencyMode: "-MD" | "-MMD",
    systemHeaders: string[] = []
  ) {
    const batches: Set<string>[] = [];
    const jobs = units.map((source) => {
      source = path.resolve(source);
      const stem = path.parse(source).name;
      let batch = batches.findIndex((names) => !names.has(stem));
      if (batch === -1) {
        batch = batches.push(new Set()) - 1;
      }
      batches[batch].add(stem);
      const cwd = path.join(scratch, `units-${batch}`);
      fs.mkdirSync(cwd, { recursive: true });
      const object = `${stem}.o`,
        rule = `${stem}.d`;
      const cache = entry(
        snapshot,
        cwd,
        { stage: "wasm-object-v2", tool, flags, dependencyMode, source },
        new Set([source, ...systemHeaders]),
        []
      );
      return { source, cwd, object, rule, cache, hit: cache.restore() };
    });
    for (const cwd of new Set(jobs.map((job) => job.cwd))) {
      const missing = jobs
        .filter((job) => job.cwd === cwd && !job.hit)
        .map((job) => job.source);
      if (missing.length) {
        execFileSync(
          compiler.includes("/") ? path.resolve(compiler) : compiler,
          [...flags, "-c", dependencyMode, "-MT", "zx", ...missing],
          { cwd, stdio: "inherit" }
        );
      }
    }
    const dependencies = jobs.flatMap(({ source, cwd, object, rule, cache, hit }) => {
      const manifest = rule + ".json";
      const file = path.join(cwd, manifest);
      if (hit) {
        return JSON.parse(fs.readFileSync(file, "utf8")) as string[][];
      }
      const paths = dependencyRules(fs.readFileSync(path.join(cwd, rule), "utf8"), cwd);
      fs.writeFileSync(file, JSON.stringify(paths));
      cache.save([object, manifest], paths, [source]);
      return paths;
    });
    return { objects: jobs.map((job) => path.join(job.cwd, job.object)), dependencies };
  }
}

function entry(
  {
    headers,
    candidates,
    before
  }: { headers: Set<string>; candidates: string; before: Map<string, string> },
  output: string,
  identity: unknown,
  files: Set<string>,
  compiled: string[],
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
  hash.update(candidates);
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
          ([file, hash]) => (before.get(file) ?? contentHash(file)) === hash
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
        if (!before.size) {
          for (const file of headers) {
            before.set(file, contentHash(file));
          }
        }
        return false;
      }
      trackHeaders(saved.dependencies);
      return true;
    },
    save(names: string[], dependencies: string | string[][], units: string[] = []) {
      const paths =
        typeof dependencies === "string"
          ? dependencyRules(dependencies, process.cwd())
          : dependencies;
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
