import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { spawnSync } from "node:child_process";
import { freezeUICompiler } from "../freeze.ts";
import { audioHost } from "./audio-host.ts";
import { browser } from "./browser.ts";
import { languages } from "./languages.ts";
import { reportExpected, silentBackends } from "../scoring.ts";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../../..");

export async function love() {
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-love-coverage-"));
  const env: NodeJS.ProcessEnv = {
    ...process.env,
    ZIRAN_ROOT: root,
    HARMONY_DESKTOP_RECOVERY: "0"
  };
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
      .readdirSync(here)
      .filter((name) => name === "cases.lua" || name.endsWith("-cases.lua"))
      .sort()
      .map((name) => fs.readFileSync(path.join(here, name), "utf8"))
      .join("\n")
      .matchAll(/test\(("(?:\\.|[^"\\])*"), ("(?:\\.|[^"\\])*")/g)
  ].map((match) => ({
    id: JSON.parse(match[1]) as string,
    feature: JSON.parse(match[2]) as string
  }));
  if (!cases.length || new Set(cases.map((test) => test.id)).size !== cases.length) {
    throw Error("Empty or duplicate LÖVE case registration");
  }
  let stopAudio: (() => Promise<void>) | undefined;
  try {
    const frozen = freezeUICompiler("love", root, scratch, env);
    const executable = path.join(scratch, "love");
    const build = spawnSync(
      "sh",
      [
        path.join(root, "tools/native-env"),
        frozen.compiler,
        "build",
        path.join(here, "driver.ts"),
        "--target",
        "native",
        "-o",
        executable
      ],
      {
        cwd: root,
        env,
        encoding: "utf8",
        timeout: 480000,
        maxBuffer: 4 * 1024 * 1024
      }
    );
    if (build.error || build.status !== 0) {
      throw Error(`LÖVE native build failed: ${build.error ?? build.stderr}`);
    }
    stopAudio = await audioHost(scratch, env);
    const result = spawnSync(
      path.join(root, "tools/private-display"),
      [
        "-s",
        "-screen 0 800x600x24 -nolisten tcp -extension RANDR",
        "sh",
        path.join(here, "window-host.sh"),
        executable
      ],
      {
        cwd: root,
        // Isolate all native save identities from the user's game data.
        env: { ...env, XDG_DATA_HOME: path.join(scratch, "saves") },
        encoding: "utf8",
        timeout: 60000,
        maxBuffer: 4 * 1024 * 1024
      }
    );
    if (result.error || result.status !== 0) {
      throw Error(`LÖVE native execution failed: ${result.error ?? result.stderr}`);
    }
    const web = path.join(scratch, "web");
    const assets = path.join(scratch, "assets");
    fs.cpSync(path.join(here, "assets"), path.join(assets, "assets"), {
      recursive: true
    });
    env.ZIRAN_WEB_ASSETS = assets;
    const webBuild = spawnSync(
      frozen.compiler,
      ["build", path.join(here, "web-driver.ts"), "--target", "web", "-o", web],
      { cwd: root, env, encoding: "utf8", timeout: 480000, maxBuffer: 4 * 1024 * 1024 }
    );
    if (webBuild.error || webBuild.status !== 0) {
      throw Error(`LÖVE browser build failed: ${webBuild.error ?? webBuild.stderr}`);
    }
    const webOutput = await browser(web, scratch, env);
    function parse(stdout: string) {
      const observed = new Map<
        string,
        { feature: string; status: "pass" | "fail"; detail: string }
      >();
      for (const line of stdout.split("\n")) {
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
      return observed;
    }
    const native = parse(result.stdout);
    const wasm = parse(webOutput);
    const results = cases.map(({ id, feature }) => {
      const value = native.get(id);
      const webValue = wasm.get(id);
      if (
        !value ||
        !webValue ||
        value.feature !== feature ||
        webValue.feature !== feature
      ) {
        throw Error(`Missing/mismatched LÖVE result: ${id}`);
      }
      return {
        id,
        feature,
        status:
          value.status === "pass" && webValue.status === "pass"
            ? ("pass" as const)
            : ("fail" as const),
        ...(value.detail || webValue.detail
          ? {
              detail: [
                value.detail && `native: ${value.detail}`,
                webValue.detail && `browser: ${webValue.detail}`
              ]
                .filter(Boolean)
                .join("\n")
            }
          : {}),
        backends: { "native Lua/C": value.status, "browser C/Wasm": webValue.status }
      };
    });
    return Object.assign(results, {
      measurement: frozen.finish(
        cases.map(({ id, feature }) => JSON.stringify([id, feature]))
      )
    });
  } finally {
    await stopAudio?.();
    fs.rmSync(scratch, {
      recursive: true,
      force: true,
      maxRetries: 5,
      retryDelay: 100
    });
  }
}

if (
  process.argv[1] &&
  pathToFileURL(path.resolve(process.argv[1])).href === import.meta.url
) {
  const reference = JSON.parse(
    fs.readFileSync(path.join(here, "inventory.json"), "utf8")
  );
  if (!(await languages())) {
    process.exitCode = 1;
  }
  const results = await love();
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
    backends: Object.fromEntries(
      ["native Lua/C", "browser C/Wasm"].map((name) => {
        const passed = results.filter(
          (r) => r.backends[name as keyof typeof r.backends] === "pass"
        ).length;
        return [name, { passed, failed: results.length - passed }];
      })
    )
  };
  const report = {
    format: 1,
    standards_conformance: "not established",
    generated_at: new Date().toISOString(),
    commit: results.measurement.capture.commit,
    suites: [
      {
        name: "love",
        measurement: results.measurement,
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
    `love: ${passed}/${results.length} cases pass on native Lua/C and browser C/Wasm; ${tested}/${features.length} API features exercised (${summary.tested_feature_percent}%).`
  );
  for (const result of results.filter((r) => r.status === "fail")) {
    console.log(`FAIL ${result.id}: ${result.detail}`);
  }
  for (const problem of silentBackends(results)) {
    console.error(`love: ${problem}`);
    process.exitCode = 1;
  }
  const expected = JSON.parse(
    fs.readFileSync(path.join(root, "tests/coverage/expected.json"), "utf8")
  );
  if (!reportExpected("love", results, expected.love, true)) {
    process.exitCode = 1;
  }
}
