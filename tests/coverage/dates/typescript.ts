// From repository root: node --experimental-strip-types tests/coverage/dates/typescript.ts
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { suite } from "../typescript/suite.ts";
import { oracle } from "../typescript/oracle.ts";
import { referenceEngine } from "../conformance/adapter.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const inventory = JSON.parse(
  fs.readFileSync(
    path.join(import.meta.dirname, "../typescript/inventory.json"),
    "utf8"
  )
);
const reference = JSON.parse(
  fs.readFileSync(
    new URL(import.meta.resolve("typescript-reference/package.json")),
    "utf8"
  )
);
if (reference.version !== inventory.sources[0].version) {
  throw Error("TypeScript reference version differs from inventory");
}
const ids: string[] = inventory.features
  .map((f) => f.id)
  .filter((id) => /^library\/(Date|Temporal|Intl\.(Resolved)?DateTime)/.test(id));
const probes = suite();
const selected = ({ feature }) => ids.includes(feature);
probes.programs = probes.programs.filter(selected);
probes.contracts = probes.contracts.filter(selected);
probes.rejections = [];

function command(exe: string, args: string[], cwd = root) {
  const r = spawnSync(exe, args, {
    cwd,
    encoding: "utf8",
    env: { ...process.env, TZ: "UTC", LANG: "en_US.UTF-8", ZIRAN_ROOT: root },
    timeout: 300000
  });
  if (r.error || r.signal) {
    throw r.error ?? Error(String(r.signal));
  }
  return { ok: r.status === 0, stdout: r.stdout, stderr: r.stderr };
}

function checked(exe: string, args: string[]) {
  const r = command(exe, args);
  if (!r.ok) {
    throw Error(r.stderr || r.stdout);
  }
  return r.stdout;
}

const compiler = path.join(root, "build/ziran-compile");
const runner = path.join(root, "build/ziran-run");
checked("make", ["-s", "build/ziran-compile", "build/ziran-run"]);
const node = referenceEngine("node", checked);
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ts-dates-"));
try {
  const dir = path.join(scratch, "typescript");
  const expected = oracle(dir, probes, command, node);
  const results: Record<
    string,
    { status: "pass" | "fail"; cases: string[]; runtime: string[] }
  > = {};
  const runtime = new Set(probes.programs.map(({ id }) => id));
  function record(feature: string, id: string, error: string) {
    const result = (results[feature] ??= { status: "pass", cases: [], runtime: [] });
    result.cases.push(id);
    if (runtime.has(id)) {
      result.runtime.push(id);
    }
    if (error) {
      result.status = "fail";
      console.error(id, error.slice(0, 250));
    }
  }
  for (const { id, feature } of probes.programs) {
    const file = path.join(dir, id);
    const compiled = command(compiler, ["source", file + ".ts", "-o", file + ".zx"]);
    const r = compiled.ok ? command(runner, [file + ".zx"]) : compiled;
    record(
      feature,
      id,
      !r.ok
        ? r.stderr || "failed"
        : r.stdout.replace(/\n$/, "") === expected[id]
          ? ""
          : `expected ${expected[id]}, got ${r.stdout.trim()}`
    );
  }
  for (const { id, feature } of probes.contracts) {
    const file = path.join(dir, id);
    const valid = command(compiler, ["check", file + ".ts"]);
    const invalid = command(compiler, ["check", file + "-invalid.ts"]);
    record(
      feature,
      id,
      !valid.ok
        ? valid.stderr || "rejected"
        : !invalid.ok && (invalid.stderr + invalid.stdout).includes("TS2322:")
          ? ""
          : "missing TS2322"
    );
  }
  for (const id of ids) {
    if (!results[id]) {
      throw Error(`Missing probe for ${id}`);
    }
  }
  fs.writeFileSync(
    path.join(import.meta.dirname, "typescript-results.json"),
    JSON.stringify(Object.fromEntries(ids.map((id) => [id, results[id]])), null, 2) +
      "\n"
  );
  const failures = ids.filter((id) => results[id].status === "fail").length;
  if (failures) {
    process.exitCode = 1;
  }
  console.log(
    `${ids.length} features, ${failures} failures, ${probes.programs.length} runtime, ${probes.contracts.length} contracts`
  );
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
