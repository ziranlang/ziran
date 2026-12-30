// The declarations and behavior fixtures are shared. Compile and execute the
// reference emitter's JavaScript independently of every TypeScript result.
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { registerLibrary } from "./registrations.ts";
import { Probes, type Program } from "../typescript/probes.ts";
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

// Keep device probes isolated from ordinary browser jobs.
function hardware(p: Program) {
  return "hardwareGPU" in p && p.hardwareGPU === true;
}

function gpuMode(env: NodeJS.ProcessEnv) {
  const mode = env.ZIRAN_COVERAGE_GPU;
  if (mode === "cpu" || mode === "hardware") return mode;
  if (mode !== undefined) throw Error("ZIRAN_COVERAGE_GPU must be cpu or hardware");
  // Respect Vulkan driver selection, including hosts restricted to lavapipe.
  const info = spawnSync("vulkaninfo", ["--summary"], {
    env,
    encoding: "utf8",
    timeout: 10000
  });
  if ((info.error as NodeJS.ErrnoException | undefined)?.code === "ENOENT") {
    return fs.existsSync("/dev/dri") &&
      fs.readdirSync("/dev/dri").some((name) => /^renderD/.test(name))
      ? "hardware"
      : "cpu";
  }
  return /deviceType\s*=\s*PHYSICAL_DEVICE_TYPE_(INTEGRATED|DISCRETE|VIRTUAL)_GPU/.test(
    info.stdout ?? ""
  )
    ? "hardware"
    : "cpu";
}

export function gpuBrowser(directory: string, env: NodeJS.ProcessEnv) {
  const cpu = gpuMode(env) === "cpu";
  const launcher = path.join(directory, cpu ? "chromium-software" : "chromium-vulkan");
  fs.mkdirSync(directory, { recursive: true });
  fs.writeFileSync(
    launcher,
    cpu
      ? `#!/bin/bash
exec "$ZIRAN_GPU_CHROMIUM" "$@" --enable-features=Vulkan --use-angle=swiftshader --use-vulkan=swiftshader --enable-unsafe-webgpu --enable-unsafe-swiftshader
`
      : `#!/bin/bash
args=()
for arg in "$@"; do
  if [[ $arg != --enable-unsafe-swiftshader ]]; then args+=("$arg"); fi
done
exec "$ZIRAN_GPU_CHROMIUM" "\${args[@]}" --enable-features=Vulkan --use-angle=vulkan --disable-software-rasterizer
`,
    { flag: "wx", mode: 0o700 }
  );
  // SwiftShader handles WebGPU. Mesa lavapipe also exposes normalized
  // 16-bit textures to ANGLE, which bundled SwiftShader alone may lack.
  const icd = "/usr/share/vulkan/icd.d";
  const mesa =
    cpu &&
    fs.existsSync(icd) &&
    fs.readdirSync(icd).find((name) => /^lvp_icd(?:\.[\w-]+)?\.json$/.test(name));
  return {
    ...(mesa && !env.VK_DRIVER_FILES && !env.VK_ICD_FILENAMES
      ? { VK_DRIVER_FILES: path.join(icd, mesa) }
      : {}),
    CHROMIUM: launcher,
    ZIRAN_GPU_CHROMIUM: env.CHROMIUM ?? "/usr/bin/chromium"
  };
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
  const gpuDirectory = path.join(directory, "hardware");
  const expected: Record<string, string> = {};
  const gpu = probes.programs.some(hardware)
    ? gpuBrowser(gpuDirectory, env)
    : undefined;
  for (const useGPU of [false, true]) {
    const programs = probes.programs.filter((p) => hardware(p) === useGPU);
    if (!programs.length) {
      continue;
    }
    // This independent control runs only in Chromium. Never compile the
    // reference adapter policy into Ziran or count it as API coverage.
    if (useGPU && gpu && programs.some((p) => p.feature.startsWith("library/GPU"))) {
      const cpu = path.basename(gpu.CHROMIUM) === "chromium-software";
      programs.unshift({
        id: "reference-adapter",
        feature: "reference-adapter",
        browser: true,
        secureContext: true,
        source: `export async function main(){const adapter=await navigator.gpu.requestAdapter();
if(!adapter)throw Error('WebGPU adapter required');print(adapter.info.isFallbackAdapter);}`,
        expected: String(cpu)
      });
    }
    const batch = Object.assign(new Probes(), probes, { programs });
    Object.assign(
      expected,
      oracle(
        useGPU ? gpuDirectory : directory,
        batch,
        (file, args, cwd) => {
          const run = (timeout: number) =>
            spawnSync(file, args, {
              cwd,
              env: useGPU ? { ...env, ...gpu } : env,
              encoding: "utf8",
              timeout,
              maxBuffer: 4 * 1024 * 1024
            });
          let result = run(180000);
          // The limit is elapsed time, so a busy machine can also reach it. Repeat the batch
          // from the start, as the other reference commands do.
          if (
            (result.error as NodeJS.ErrnoException | undefined)?.code === "ETIMEDOUT"
          ) {
            result = run(900000);
          }
          if (result.error) {
            throw result.error;
          }
          if (result.signal) {
            throw Error(`Reference exited on ${result.signal}`);
          }
          return {
            ok: result.status === 0,
            stdout: result.stdout,
            stderr: result.stderr
          };
        },
        referenceNode
      )
    );
  }
  delete expected["reference-adapter"];
  const sources = path.join(directory, "oracle");
  const gpuSources = path.join(gpuDirectory, "oracle");
  // Hash both the independently generated modules and their actual observations.
  const evidence = () =>
    JSON.stringify(
      probes.programs.map((p) => {
        const { id, feature, browser, secureContext } = p;
        return [
          id,
          feature,
          hardware(p)
            ? path.basename(gpu!.CHROMIUM)
            : secureContext
              ? "chromium-secure"
              : browser
                ? "chromium"
                : "node",
          fs.readFileSync(
            path.join(hardware(p) ? gpuSources : sources, id + ".js"),
            "utf8"
          ),
          expected[id]
        ];
      })
    );
  return { sources, gpuSources, gpu, expected, evidence };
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
  for (const mode of ["node", "browser", "hardware"]) {
    const browser = mode !== "node";
    const useGPU = mode === "hardware";
    const programs = probes.programs.filter((p) => {
      if (Boolean(p.browser) !== browser || hardware(p) !== useGPU) return false;
      // Missing reference support must never earn a pass or prevent WebGPU
      // comparisons in the same batch.
      if (
        useGPU &&
        p.feature.startsWith("library/EXT_texture_norm16.") &&
        library.expected[p.id] === "EXT_texture_norm16 unavailable"
      ) {
        results.set(p.id, {
          id: p.id,
          feature: p.feature,
          status: "fail",
          backends: { reference: "fail" },
          detail: library.expected[p.id]
        });
        return false;
      }
      return true;
    });
    if (!programs.length) {
      continue;
    }
    const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
    let directory = artifacts.directory;
    if (useGPU) {
      // A separate set of DOM workers shares the same captured native inputs.
      directory = path.join(directory, "hardware-workers");
      fs.mkdirSync(directory);
      for (const name of ["zx-html.so", "runtime.o", "compiled_main.c", "zx"]) {
        fs.symlinkSync(
          path.join(artifacts.directory, name),
          path.join(directory, name)
        );
      }
    }
    const rows = await runPrograms(
      {
        ...artifacts,
        directory,
        javascript: {
          sources: useGPU ? library.gpuSources : library.sources,
          include,
          browser
        }
      },
      {
        ...env,
        ...(useGPU ? library.gpu : {}),
        ZIRAN_COVERAGE_JOBS: String(browser ? Math.min(jobs, useGPU ? 2 : 6) : jobs)
      },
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
