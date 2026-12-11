import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { spawnSync } from "node:child_process";
import { buildCompiler } from "../compiler.ts";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../../..");

export function love() {
  buildCompiler();
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-love-coverage-"));
  const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
  for (const name of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[name];
  }
  const cases = [
    ...fs
      .readFileSync(path.join(here, "cases.lua"), "utf8")
      .matchAll(/test\("([^"]+)", "([^"]+)"/g)
  ].map((match) => ({ id: match[1], feature: match[2] }));
  if (!cases.length || new Set(cases.map((test) => test.id)).size !== cases.length) {
    throw Error("Empty or duplicate LÖVE case registration");
  }
  try {
    const executable = path.join(scratch, "love");
    const build = spawnSync(
      path.join(root, "ziran"),
      ["build", path.join(here, "driver.ts"), "--target", "native", "-o", executable],
      {
        cwd: root,
        env,
        encoding: "utf8",
        timeout: 180000,
        maxBuffer: 4 * 1024 * 1024
      }
    );
    if (build.error || build.status !== 0) {
      throw Error(`LÖVE native build failed: ${build.error ?? build.stderr}`);
    }
    const result = spawnSync(
      "xvfb-run",
      ["-a", "-s", "-screen 0 800x600x24 -nolisten tcp", executable],
      {
        cwd: root,
        env,
        encoding: "utf8",
        timeout: 60000,
        maxBuffer: 4 * 1024 * 1024
      }
    );
    if (result.error || result.status !== 0) {
      throw Error(`LÖVE native execution failed: ${result.error ?? result.stderr}`);
    }
    const observed = new Map<
      string,
      { feature: string; status: "pass" | "fail"; detail: string }
    >();
    for (const line of result.stdout.split("\n")) {
      if (!line.startsWith("LOVE_CASE\t")) {
        continue;
      }
      const [, id, feature, status, ...detail] = line.split("\t");
      if (observed.has(id) || !["pass", "fail"].includes(status)) {
        throw Error(`Invalid LÖVE result: ${line}`);
      }
      observed.set(id, {
        feature,
        status: status as "pass" | "fail",
        detail: detail.join(" ")
      });
    }
    if (observed.size !== cases.length) {
      throw Error("LÖVE execution did not report every registered case");
    }
    return cases.map(({ id, feature }) => {
      const value = observed.get(id);
      if (!value || value.feature !== feature) {
        throw Error(`Missing/mismatched LÖVE result: ${id}`);
      }
      return {
        id,
        feature,
        status: value.status,
        ...(value.detail ? { detail: value.detail } : {}),
        backends: { "native Lua/C": value.status }
      };
    });
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}

if (
  process.argv[1] &&
  pathToFileURL(path.resolve(process.argv[1])).href === import.meta.url
) {
  const reference = JSON.parse(
    fs.readFileSync(path.join(here, "inventory.json"), "utf8")
  );
  const commit = spawnSync("git", ["rev-parse", "HEAD"], {
    cwd: root,
    encoding: "utf8"
  }).stdout.trim();
  const results = love();
  const ids = new Set(reference.features.map((f: { id: string }) => f.id));
  for (const result of results) {
    if (!ids.has(result.feature)) {
      throw Error(`Absent API feature: ${result.feature}`);
    }
  }
  const features = reference.features.map((f: { id: string; category: string }) => {
    const cases = results.filter((r) => r.feature === f.id);
    return {
      ...f,
      status: cases.length
        ? cases.every((r) => r.status === "pass")
          ? "pass"
          : "fail"
        : "untested",
      cases: cases.map((r) => r.id)
    };
  });
  const percent = (n: number, total: number) => Number(((100 * n) / total).toFixed(2));
  const categories = Object.fromEntries(
    [...new Set<string>(features.map((f: { category: string }) => f.category))].map(
      (category) => {
        const members = features.filter(
          (f: { category: string }) => f.category === category
        );
        const passing = members.filter(
          (f: { status: string }) => f.status === "pass"
        ).length;
        const failing = members.filter(
          (f: { status: string }) => f.status === "fail"
        ).length;
        return [
          category,
          {
            total: members.length,
            tested: passing + failing,
            passing,
            failing,
            untested: members.length - passing - failing,
            tested_percent: percent(passing + failing, members.length)
          }
        ];
      }
    )
  );
  const passed = results.filter((r) => r.status === "pass").length;
  const tested = features.filter(
    (f: { status: string }) => f.status !== "untested"
  ).length;
  const summary = {
    features: features.length,
    tested_features: tested,
    untested_features: features.length - tested,
    tested_feature_percent: percent(tested, features.length),
    cases: results.length,
    passed,
    failed: results.length - passed,
    case_pass_percent: percent(passed, results.length),
    inventory_complete: tested === features.length && passed === results.length,
    backends: { "native Lua/C": { passed, failed: results.length - passed } }
  };
  const report = {
    format: 1,
    standards_conformance: "not established",
    generated_at: new Date().toISOString(),
    commit,
    suites: [
      {
        name: "love",
        inventory_version: reference.sources[0].version,
        sources: reference.sources,
        excluded: reference.excluded,
        summary,
        categories,
        results,
        features
      }
    ]
  };
  const args = process.argv.slice(2);
  if (args.length && (args[0] !== "--output" || args.length !== 2)) {
    throw Error("Use --output PATH");
  }
  if (args[0]) {
    fs.writeFileSync(path.resolve(args[1]), JSON.stringify(report, null, 2) + "\n");
  }
  console.log(
    `love: ${passed}/${results.length} native Lua/C cases pass; ${tested}/${features.length} API features exercised (${summary.tested_feature_percent}%).`
  );
  for (const result of results.filter((r) => r.status === "fail")) {
    console.log(`FAIL ${result.id}: ${result.detail}`);
  }
}
