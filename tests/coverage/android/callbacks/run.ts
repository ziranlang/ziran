import { verifyCalls } from "./verify.ts";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freeze } from "../../freeze.ts";

const here = import.meta.dirname;
const root = path.resolve(here, "../../../..");
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "android-callbacks-"));

function run(command: string, args: string[]) {
  return execFileSync(command, args, {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: root, ZIRAN_JAVA_ENUM_SDK: "android-37.0" },
    encoding: "utf8",
    stdio: ["ignore", "pipe", "inherit"],
    maxBuffer: 16 * 1024 * 1024
  });
}

const hash = (source: string) => createHash("sha256").update(source).digest("hex");
type Probe = { name: string; source: string; ids: string[] };
try {
  const { jar, sha256, probes }: { jar: string; sha256: string; probes: Probe[] } =
    JSON.parse(
      run("python3", [
        path.join(here, "generate.py"),
        "--probes",
        ...(process.argv.includes("--shared") ? ["--shared"] : [])
      ])
    );
  const check = process.argv[2] === "--check";
  if (!check && !process.argv[2]) {
    throw Error("Provide a report filename or --check for a quick interpreter check");
  }
  const loader = path.resolve(here, "../SdkProbeLoader.java");
  const classes = path.join(dir, "classes");
  fs.mkdirSync(classes);
  run("javac", ["--release", "21", "-d", classes, loader]);
  const frozen = check ? undefined : freeze("java", root, dir, run);
  const references: string[] = [];
  const seen = new Set<string>();
  const rows = [];
  for (const { name, source, ids } of probes) {
    const file = path.join(dir, name + ".java");
    const image = path.join(dir, name + ".zx");
    fs.writeFileSync(file, source);
    run("javac", [
      "-source",
      "8",
      "-target",
      "8",
      "-bootclasspath",
      jar,
      "-Xlint:none",
      "-d",
      classes,
      file
    ]);
    const reference = run("java", [
      "-cp",
      classes,
      "SdkProbeLoader",
      jar,
      classes,
      name
    ]);
    if (reference !== "true\n".repeat(ids.length)) {
      throw Error(`Unexpected Java dispatch for ${name}: ${reference}`);
    }
    references.push(reference);
    run(frozen?.compiler ?? "build/ziran-compile", ["source", file, "-o", image]);
    const results: Record<string, string> = {
      zx: run(frozen?.runner ?? "build/ziran-run", [image])
    };
    if (frozen) {
      results.portable = run(process.execPath, [frozen.worker, image]);
      results.native = run(frozen.native(image), []);
    }
    for (const [target, output] of Object.entries(results)) {
      if (output !== reference) {
        throw Error(`${name} ${target} mismatch: ${output}`);
      }
    }
    for (const id of ids) {
      if (seen.has(id)) {
        throw Error(`Duplicate callback ${id}`);
      }
      seen.add(id);
    }
    rows.push({
      name,
      ids,
      source_sha256: hash(source),
      outputs: { ...results, reference }
    });
    console.log(name, ids.length, "matched", Object.keys(results).join(", "));
  }
  if (!seen.size) {
    throw Error("No callback methods selected");
  }
  verifyCalls(classes, probes);
  if (frozen) {
    fs.writeFileSync(
      process.argv[2],
      JSON.stringify({
        scope: "Android interface dispatch only",
        sdk_sha256: sha256,
        loader_sha256: hash(fs.readFileSync(loader, "utf8")),
        verified: seen.size,
        probes: rows,
        ...frozen.finish(references)
      })
    );
  }
  console.log(seen.size, "distinct callback methods");
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}
