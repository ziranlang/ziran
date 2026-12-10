// Builds the pinned official Lua interpreter once per user cache.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { createHash } from "node:crypto";
import { spawnSync } from "node:child_process";

type Source = { version: string; url: string; sha256: string };

function cacheRoot() {
  const base = process.env.XDG_CACHE_HOME || path.join(os.homedir(), ".cache");
  return path.join(base, "ziran", "coverage");
}

function run(executable: string, argv: string[], cwd: string) {
  const result = spawnSync(executable, argv, { cwd, encoding: "utf8" });
  if (result.error) {
    throw result.error;
  }
  if (result.status !== 0) {
    throw Error(`${executable} ${argv.join(" ")}\n${result.stderr.slice(-3000)}`);
  }
}

async function download(source: Source) {
  const response = await fetch(source.url);
  if (!response.ok) {
    throw Error(`${source.url}: HTTP ${response.status}`);
  }
  const bytes = Buffer.from(await response.arrayBuffer());
  const digest = createHash("sha256").update(bytes).digest("hex");
  if (digest !== source.sha256) {
    throw Error(
      `${source.url}: SHA-256 ${digest} does not match the pinned ${source.sha256}`
    );
  }
  return bytes;
}

export async function luaOracle(source: Source) {
  const directory = path.join(
    cacheRoot(),
    `lua-${source.version}-${source.sha256.slice(0, 12)}`
  );
  const executable = path.join(directory, "lua");
  if (fs.existsSync(executable)) {
    return executable;
  }
  fs.mkdirSync(cacheRoot(), { recursive: true });
  const staging = fs.mkdtempSync(path.join(cacheRoot(), "staging-"));
  try {
    const archive = path.join(staging, "lua.tar.gz");
    fs.writeFileSync(archive, await download(source));
    run("tar", ["-xzf", archive], staging);
    const sources = path.join(staging, `lua-${source.version}`, "src");
    const files = fs
      .readdirSync(sources)
      .filter((name) => name.endsWith(".c") && !["luac.c", "print.c"].includes(name));
    run(
      process.env.CC ?? "cc",
      ["-std=gnu99", "-O2", "-DLUA_USE_POSIX", "-w", ...files, "-lm", "-o", "lua"],
      sources
    );
    fs.mkdirSync(directory, { recursive: true });
    fs.renameSync(path.join(sources, "lua"), executable);
    return executable;
  } finally {
    fs.rmSync(staging, { recursive: true, force: true });
  }
}
