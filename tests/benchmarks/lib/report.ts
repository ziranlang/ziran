import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { gzipSync } from "node:zlib";

export interface Stats {
  n: number;
  median: number;
  p95: number;
  min: number;
  max: number;
  mean: number;
  stdev: number;
}

// Median and p95 use the raw per-run milliseconds; p95 is the nearest-rank value.
export function statistics(ms: number[]): Stats {
  const sorted = [...ms].sort((a, b) => a - b);
  const n = sorted.length;
  const median = n % 2 ? sorted[(n - 1) / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2;
  const p95 = sorted[Math.ceil(0.95 * n) - 1];
  const mean = sorted.reduce((a, b) => a + b, 0) / n;
  const stdev = Math.sqrt(sorted.reduce((a, b) => a + (b - mean) ** 2, 0) / n);
  return { n, median, p95, min: sorted[0], max: sorted[n - 1], mean, stdev };
}

export function batches(pairs: number) {
  return Array.from({ length: pairs }, () => ({ ms: [] as number[] }));
}

export function sha256(source: string | Buffer) {
  return createHash("sha256").update(source).digest("hex");
}

export function revision(folder: string) {
  const git = (...args: string[]) =>
    execFileSync("git", args, { cwd: folder, encoding: "utf8" }).trim();
  return {
    base: git("rev-parse", "HEAD"),
    modified: !!git("status", "--porcelain", "--untracked-files=no")
  };
}

export function version(root: string, name: string) {
  return JSON.parse(
    fs.readFileSync(path.join(root, "node_modules", name, "package.json"), "utf8")
  ).version;
}

// Registers one staged file per URL path and reports its transfer size.
export function artifacts(dir: string, files: string[], assets: Map<string, Buffer>) {
  return files.map((file) => {
    const bytes = fs.readFileSync(path.join(dir, file));
    assets.set(`/${path.basename(dir)}/${file}`, bytes);
    return {
      file,
      bytes: bytes.length,
      gzip: gzipSync(bytes, { level: 9 }).length,
      sha256: sha256(bytes)
    };
  });
}
