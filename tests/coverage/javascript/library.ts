// The declarations and behavior fixtures are shared. Compile and execute the
// reference emitter's JavaScript independently of every TypeScript result.
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { registerLibrary } from "./registrations.ts";
import { oracle } from "../typescript/oracle.ts";
import { baseProbes } from "../typescript/suite.ts";
import { runPrograms } from "../typescript/programs.ts";

export function libraryProbes(limit: number, selected?: Set<string>) {
  const probes = baseProbes();
  const sharedCount = probes.programs.length;
  registerLibrary(probes);
  probes.contracts = [];
  probes.rejections = [];
  // Keep the established JavaScript case when the shared suite adds the same
  // ID for the same API. Distinct cases and conflicts within a suite stay visible.
  const local = new Map(
    probes.programs.slice(sharedCount).map(({ id, feature }) => [id, feature])
  );
  probes.programs = probes.programs.filter(
    ({ id, feature }, index) =>
      feature.startsWith("library/") &&
      (index >= sharedCount || local.get(id) !== feature)
  );
  if (selected) {
    probes.programs = probes.programs.filter(({ id }) => selected.has(`api/${id}`));
  } else {
    probes.programs = probes.programs.slice(0, limit);
  }
  return probes;
}

export function prepareLibrary(
  directory: string,
  env: NodeJS.ProcessEnv,
  referenceNode: string,
  version: string,
  probes: ReturnType<typeof libraryProbes>
) {
  const installed = JSON.parse(
    fs.readFileSync(
      new URL(import.meta.resolve("typescript-reference/package.json")),
      "utf8"
    )
  );
  if (version !== installed.version) {
    throw Error(`JavaScript library fixtures require TypeScript ${version}`);
  }
  const expected = oracle(
    directory,
    probes,
    (file, args, cwd) => {
      const run = (timeout: number) =>
        spawnSync(file, args, {
          cwd,
          env,
          encoding: "utf8",
          timeout,
          maxBuffer: 4 * 1024 * 1024
        });
      let result = run(180000);
      // The limit is elapsed time, so a busy machine can also reach it. Repeat the batch
      // from the start, as the other reference commands do.
      if ((result.error as NodeJS.ErrnoException | undefined)?.code === "ETIMEDOUT") {
        result = run(900000);
      }
      if (result.error) {
        throw result.error;
      }
      if (result.signal) {
        throw Error(`Reference exited on ${result.signal}`);
      }
      return { ok: result.status === 0, stdout: result.stdout, stderr: result.stderr };
    },
    referenceNode
  );
  const sources = path.join(directory, "oracle");
  // Hash both the independently generated modules and their actual observations.
  const evidence = () =>
    JSON.stringify(
      probes.programs.map(({ id, feature, browser, secureContext }) => [
        id,
        feature,
        secureContext ? "chromium-secure" : browser ? "chromium" : "node",
        fs.readFileSync(path.join(sources, id + ".js"), "utf8"),
        expected[id]
      ])
    );
  return { sources, expected, evidence };
}

export async function runLibrary(
  artifacts: Parameters<typeof runPrograms>[0],
  env: NodeJS.ProcessEnv,
  probes: ReturnType<typeof libraryProbes>,
  library: ReturnType<typeof prepareLibrary>,
  include: string
) {
  const results = new Map<string, Awaited<ReturnType<typeof runPrograms>>[number]>();
  // Each portable DOM job starts a private browser, unlike a plain Node worker.
  for (const browser of [false, true]) {
    const programs = probes.programs.filter((p) => Boolean(p.browser) === browser);
    if (!programs.length) {
      continue;
    }
    const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
    const rows = await runPrograms(
      { ...artifacts, javascript: { sources: library.sources, include, browser } },
      { ...env, ZIRAN_COVERAGE_JOBS: String(browser ? Math.min(jobs, 6) : jobs) },
      programs,
      library.expected
    );
    for (const row of rows) {
      results.set(row.id, row);
    }
  }
  return probes.programs.map(({ id, browser, feature }) => {
    const row = results.get(id);
    if (!row || row.feature !== feature) {
      throw Error(`Missing JavaScript result ${id}`);
    }
    return {
      ...row,
      id: `api/${id}`,
      reference: browser ? "chromium" : "node",
      expected: library.expected[id]
    };
  });
}
