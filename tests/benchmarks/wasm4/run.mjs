import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { buildSync } from "esbuild";
import { readerSetup } from "../../../src/zx/reader.ts";
import { chromium } from "playwright-core";

const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
const options = {};
for (let i = 2; i < process.argv.length; i++) {
  const argument = process.argv[i];
  if (argument === "--keep" || argument === "--offline") {
    options[argument.slice(2)] = true;
  } else if (["--output", "--work"].includes(argument) && process.argv[i + 1]) {
    options[argument.slice(2)] = path.resolve(process.argv[++i]);
  } else {
    throw Error(`Unknown or incomplete argument: ${argument}`);
  }
}
if (!options.output) {
  throw Error("Expected --output FILE");
}
if (options.work && fs.existsSync(options.work)) {
  throw Error(
    "Fresh --work directory required; inspect saved receipts before retrying"
  );
}
const work = options.work || fs.mkdtempSync(path.join(os.tmpdir(), "zx-wasm4-"));
fs.mkdirSync(work, { recursive: true });
const available =
  Number(
    fs.readFileSync("/proc/meminfo", "utf8").match(/^MemAvailable:\s+(\d+)/m)?.[1]
  ) * 1024;
if (available < 6 * 1024 ** 3) {
  throw Error("Need 4GiB task allowance plus 2GiB host headroom");
}
fs.writeFileSync(
  path.join(work, "submitted.json"),
  JSON.stringify(
    {
      started: new Date().toISOString(),
      command: process.argv,
      available_memory_bytes: available,
      task_memory_allowance_bytes: 4 * 1024 ** 3,
      host_headroom_bytes: 2 * 1024 ** 3
    },
    null,
    2
  ) + "\n"
);
const version = "2.7.1";
const repetitions = 128;
const workloads = [
  ["Lines", "Horizontal lines", "48 pixels each"],
  ["Lines", "Vertical lines", "48 pixels each"],
  ["Lines", "Spokes", "Lines to the center"],
  ["Shapes", "Rectangles", "13 × 9, fill and outline"],
  ["Shapes", "Ovals", "13 × 9, fill and outline"],
  ["Sprites", "Monochrome sprites", "8 × 8, flipped and rotated"],
  ["Sprites", "Four-color sprites", "8 × 8, flipped and rotated"],
  ["Sprites", "Atlas regions", "5 × 4 cutouts, transparency and rotation"],
  ["Text", "Bitmap labels", "Two 8 × 8 glyphs per label"]
].map(([group, name, description]) => ({
  group,
  name,
  work: `96 draws · ${description}`,
  zx: [],
  wasm4: []
}));

function revision(dir, paths) {
  const git = (...args) =>
    execFileSync("git", args, { cwd: dir, encoding: "utf8" }).trim();
  return {
    base: git("rev-parse", "HEAD"),
    modified: !!git("status", "--porcelain", "--", ...paths)
  };
}

function hash(file) {
  return createHash("sha256").update(fs.readFileSync(file)).digest("hex");
}

function inputs() {
  const files = ["Makefile", "tools/compiler-cache.py", "package-lock.json"];
  for (const directory of ["src", "modules/wasm4", "tests/benchmarks/wasm4"]) {
    for (const relative of fs.readdirSync(path.join(root, directory), {
      recursive: true
    })) {
      const file = path.join(directory, relative);
      if (
        fs.lstatSync(path.join(root, file)).isFile() &&
        /\.(?:c|h|ts|mjs|js|json|sh)$/.test(file)
      ) {
        files.push(file);
      }
    }
  }
  return Object.fromEntries(
    files.sort().map((file) => [file, hash(path.join(root, file))])
  );
}

function build() {
  const run = (command, ...args) =>
    execFileSync(command, args, { cwd: work, stdio: "inherit" });
  run(
    "npm",
    "install",
    "--no-fund",
    "--no-audit",
    "--prefer-offline",
    ...(options.offline ? ["--offline"] : []),
    `wasm4@${version}`
  );
  if (
    JSON.parse(
      fs.readFileSync(path.join(work, "node_modules/wasm4/package.json"), "utf8")
    ).version !== version
  ) {
    throw Error("Unexpected stock WASM-4 version");
  }
  // Put the unchanged cart beside the upstream C header for the WebAssembly build.
  fs.copyFileSync(path.join(here, "cart.c"), path.join(work, "cart.c"));
  run(
    "clang-19",
    "--target=wasm32",
    "-Oz",
    "-ffreestanding",
    "-nostdlib",
    "-Inode_modules/wasm4/assets/templates/c/src",
    "-c",
    "cart.c",
    "-o",
    "cart.o"
  );
  run(
    "wasm-ld-19",
    "--no-entry",
    "--import-memory",
    "--initial-memory=65536",
    "--max-memory=65536",
    "--stack-first",
    "-z",
    "stack-size=14752",
    "--export=draw",
    "--export=reset",
    "--export=checksum",
    "--strip-all",
    "cart.o",
    "-o",
    "cart.wasm"
  );
  run("./node_modules/.bin/w4", "bundle", "cart.wasm", "--html", "stock.html");
  execFileSync("make", ["-s", "-j1", "build/ziran-compile"], {
    cwd: root,
    stdio: "inherit",
    env: { ...process.env, MAKEFLAGS: "-j1" }
  });
  fs.copyFileSync(
    path.join(root, "build/ziran-compile"),
    path.join(work, "ziran-compile")
  );
  execFileSync(
    path.join(work, "ziran-compile"),
    [
      "build",
      path.join(here, "bench.ts"),
      "--target",
      "zx",
      "-o",
      path.join(work, "bench.zx")
    ],
    {
      cwd: root,
      stdio: "inherit",
      env: { ...process.env, ZIRAN_ROOT: root, MAKEFLAGS: "-j1" }
    }
  );
  return buildSync({
    loader: { ".wasm": "binary" },
    target: "es2022",
    stdin: {
      resolveDir: root,
      contents:
        readerSetup() +
        `import {Runtime} from './src/platform/web/runtime.ts';
    import {decode} from './src/zx/format.ts';
    const program = decode(new Uint8Array(await (await fetch('/bench.zx')).arrayBuffer()));
    const runtime = new Runtime(program);
    await runtime.prepare();
    const id = program.strings[program.modules[program.root].id];
    window.cart = {draw:runtime.export(id,'batch'), reset:runtime.export(id,'clear'),checksum:runtime.export(id,'check')};
    window.startProfile = () => {
      const counts = {numeric_attempts:0,numeric_success:0,numeric_guard_rejections:0,interpreted_entries:0};
      const kernels = {};
      for (const key of Object.keys(runtime.numeric || {})) {
        const original = runtime.numeric[key];
        runtime.numeric[key] = (...args) => {
          counts.numeric_attempts++;
          const value = original(...args);
          if (value === false) counts.numeric_guard_rejections++;
          else {counts.numeric_success++; kernels[key] = (kernels[key] || 0) + 1;}
          return value;
        };
      }
      const execute = runtime.execute.bind(runtime);
      runtime.execute = (...args) => {counts.interpreted_entries++;return execute(...args);};
      // The next draw mutates the live counters. Snapshot both levels.
      window.readProfile = () => ({...counts,kernels:{...kernels},
        image_bodies:program.functions.length,
        javascript_compiled_bodies:Object.keys(runtime.compiled || {}).length,
        numeric_candidates:runtime.numericCandidates?.length || 0,
        numeric_linked_roots:Object.keys(runtime.numeric || {}).length,
        scope:'Separate diagnostic: numeric root attempts and interpreter entry calls; JavaScript body entries and internal Wasm graph calls are not counted.'});
    };`
    },
    format: "esm",
    bundle: true,
    write: false
  }).outputFiles[0].text;
}

async function measure(runtime, script, diagnostic = false) {
  const browser = await chromium.launch({
    executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
    headless: true
  });
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on("pageerror", (error) => errors.push(error.message));
    const html =
      runtime === "zx"
        ? `<script type="module">${script}</script>`
        : fs.readFileSync(path.join(work, "stock.html"), "utf8");
    await page.route("**/*", (route) => {
      const url = new URL(route.request().url());
      const headers = {
        "Cross-Origin-Opener-Policy": "same-origin",
        "Cross-Origin-Embedder-Policy": "require-corp"
      };
      if (url.pathname === "/bench.zx") {
        return route.fulfill({ path: path.join(work, "bench.zx"), headers });
      }
      if (url.pathname === "/") {
        return route.fulfill({ body: html, contentType: "text/html", headers });
      }
      return route.abort();
    });
    if (runtime === "wasm4") {
      // Capture the exports of the actual instance made by the stock player.
      await page.addInitScript(() => {
        const instantiate = WebAssembly.instantiate;
        WebAssembly.instantiate = async (...args) => {
          const result = await instantiate(...args);
          if (result.instance?.exports.checksum) {
            window.cart = result.instance.exports;
          }
          return result;
        };
      });
    }
    await page.goto("http://127.0.0.1/");
    await page.waitForFunction(() => !!window.cart, null, { timeout: 15000 });
    if (diagnostic) {
      await page.evaluate(() => window.startProfile());
    }
    const results = await page.evaluate(
      ({ count, diagnostic, repetitions }) => {
        if (!crossOriginIsolated) {
          throw Error("High resolution timing requires cross-origin isolation");
        }
        const { draw, reset, checksum } = window.cart;
        const batches = [];
        for (let task = 0; task < count; task++) {
          const ms = [],
            elapsed_ms = [],
            hashes = [],
            reference_hashes = [],
            drawProfiles = [];
          for (let seed = 0; seed < 7; seed++) {
            if (!diagnostic) {
              reset();
              draw(task, seed);
              reference_hashes.push(checksum() >>> 0);
            }
            reset();
            const profileBefore = diagnostic ? window.readProfile() : undefined;
            const start = performance.now();
            for (let repeat = 0; repeat < repetitions; repeat++) {
              draw(task, seed);
            }
            const elapsed = performance.now() - start;
            if (diagnostic) {
              const profileAfter = window.readProfile();
              const delta = {};
              for (const key of [
                "numeric_attempts",
                "numeric_success",
                "numeric_guard_rejections",
                "interpreted_entries"
              ]) {
                delta[key] = profileAfter[key] - profileBefore[key];
              }
              delta.kernels = Object.fromEntries(
                Object.entries(profileAfter.kernels)
                  .map(([key, value]) => [
                    key,
                    value - (profileBefore.kernels[key] || 0)
                  ])
                  .filter(([, value]) => value > 0)
              );
              const hits = Object.values(delta.kernels).reduce(
                (sum, count) => sum + count,
                0
              );
              if (hits !== delta.numeric_success) {
                throw Error(`Inconsistent numeric kernel counts for ${task}/${seed}`);
              }
              drawProfiles.push(delta);
            }
            if (seed >= 2) {
              elapsed_ms.push(elapsed);
              ms.push(elapsed / repetitions);
            }
            const hash = checksum() >>> 0;
            if (!diagnostic && hash !== reference_hashes[seed]) {
              throw Error(`Repeated draw changed framebuffer for ${task}/${seed}`);
            }
            hashes.push(hash);
          }
          batches.push({
            ms,
            elapsed_ms,
            hashes,
            ...(!diagnostic ? { reference_hashes } : { drawProfiles })
          });
        }
        return batches;
      },
      { count: workloads.length, diagnostic, repetitions: diagnostic ? 1 : repetitions }
    );
    if (errors.length) {
      throw Error(`Browser errors: ${errors.join("; ")}`);
    }
    return {
      results,
      version: browser.version(),
      profile: diagnostic ? await page.evaluate(() => window.readProfile()) : undefined
    };
  } finally {
    await browser.close();
  }
}

try {
  const before = inputs();
  fs.writeFileSync(
    path.join(work, "inputs-before.json"),
    JSON.stringify(before, null, 2) + "\n"
  );
  const script = build();
  const image = fs.readFileSync(path.join(work, "bench.zx"));
  // Both revisions require compact instructions, blocks and text (7).
  // Parents (16) and lines (32) are independent optional tables.
  if (
    image.subarray(0, 4).toString() !== "ZX01" ||
    ![1, 2].includes(image.readUInt32LE(4)) ||
    image.readUInt32LE(8) !== image.length ||
    ![7, 23, 39, 55].includes(image.readUInt32LE(12))
  ) {
    throw Error("Expected a complete ZX01 image");
  }
  fs.writeFileSync(path.join(work, "zx-browser.js"), script);
  const report = {
    measured: new Date().toISOString(),
    platform: { id: "web", execution: "browser" },
    cpu: os.cpus()[0].model,
    system: `${os.type()} ${os.release()}`,
    pairs: 4,
    samples: 5,
    warmups: 2,
    timing: {
      repetitions,
      draws_per_call: 96,
      unit: "milliseconds per draw call",
      normalization: "elapsed_ms / repetitions",
      reference: "Each repeated framebuffer must match an untimed single call",
      diagnostic_repetitions: 1
    },
    ziran: revision(root, ["src", "ziran", "Makefile"]),
    module: revision(path.join(root, "modules/wasm4"), ["."]),
    wasm4: version,
    sha256: {
      "cart.c": hash(path.join(work, "cart.c")),
      "cart.wasm": hash(path.join(work, "cart.wasm")),
      "bench.zx": hash(path.join(work, "bench.zx")),
      "zx-browser.js": createHash("sha256").update(script).digest("hex"),
      compiler: hash(path.join(work, "ziran-compile")),
      "wasm4.h": hash(
        path.join(work, "node_modules/wasm4/assets/templates/c/src/wasm4.h")
      ),
      "stock.html": hash(path.join(work, "stock.html")),
      "wasm4-package-lock.json": hash(path.join(work, "package-lock.json"))
    },
    workloads
  };
  const tools = Object.fromEntries(
    ["clang-19", "wasm-ld-19", "chromium", "node"].map((name) => {
      const executable = fs.realpathSync(
        name === "chromium"
          ? process.env.CHROMIUM || "/usr/bin/chromium"
          : execFileSync("which", [name], { encoding: "utf8" }).trim()
      );
      return [name, { path: executable, sha256: hash(executable) }];
    })
  );
  if ((process.env.CHROMIUM || "/usr/bin/chromium") === "/usr/bin/chromium") {
    tools["chromium-binary"] = {
      path: "/usr/lib/chromium/chromium",
      sha256: hash("/usr/lib/chromium/chromium")
    };
  }
  report.toolchains = tools;
  for (let pair = 0; pair < 4; pair++) {
    for (const runtime of pair % 2 ? ["zx", "wasm4"] : ["wasm4", "zx"]) {
      console.log(`Pair ${pair + 1}/4 ${runtime}`);
      const run = await measure(runtime, script);
      if (report.chromium && report.chromium !== run.version) {
        throw Error("Browser changed");
      }
      report.chromium = run.version;
      for (const [index, batch] of run.results.entries()) {
        if (
          batch.ms.length !== 5 ||
          batch.ms.some((t) => !Number.isFinite(t) || t <= 0)
        ) {
          throw Error(`Invalid samples for ${workloads[index].name}: ${batch.ms}`);
        }
        const row = workloads[index];
        if (batch.hashes.length !== 7 || new Set(batch.hashes).size < 2) {
          throw Error(`Missing or unchanging framebuffer for ${row.name}`);
        }
        const reference = row.wasm4[0]?.hashes;
        if (reference && batch.hashes.some((value, i) => value !== reference[i])) {
          throw Error(
            `Framebuffer mismatch for ${row.name}: ${batch.hashes} vs ${reference}`
          );
        }
        row[runtime].push(batch);
      }
    }
  }
  const diagnostic = await measure("zx", script, true);
  if (diagnostic.version !== report.chromium) {
    throw Error("Diagnostic browser changed");
  }
  for (const [index, batch] of diagnostic.results.entries()) {
    if (
      batch.hashes.some(
        (value, seed) => value !== workloads[index].wasm4[0].hashes[seed]
      )
    ) {
      throw Error("Diagnostic framebuffer mismatch");
    }
  }
  report.execution = {
    ...diagnostic.profile,
    draws: diagnostic.results.map((batch, index) => ({
      name: workloads[index].name,
      batches: batch.drawProfiles
    }))
  };
  const after = inputs();
  fs.writeFileSync(
    path.join(work, "inputs-after.json"),
    JSON.stringify(after, null, 2) + "\n"
  );
  if (JSON.stringify(before) !== JSON.stringify(after)) {
    throw Error("Canonical inputs changed during capture");
  }
  for (const tool of Object.values(tools)) {
    if (hash(tool.path) !== tool.sha256) {
      throw Error("Toolchain changed during capture");
    }
  }
  if (hash(path.join(root, "build/ziran-compile")) !== report.sha256.compiler) {
    throw Error("Compiler changed during capture");
  }
  for (const name of [
    "cart.c",
    "cart.wasm",
    "bench.zx",
    "zx-browser.js",
    "stock.html"
  ]) {
    if (hash(path.join(work, name)) !== report.sha256[name]) {
      throw Error(`Artifact changed during capture: ${name}`);
    }
  }
  report.provenance = {
    source_files: Object.keys(before).length,
    source_snapshot_sha256: hash(path.join(work, "inputs-before.json")),
    canonical_inputs_unchanged: true,
    tools_unchanged: true
  };
  report.finished = new Date().toISOString();
  fs.writeFileSync(options.output, JSON.stringify(report, null, 2) + "\n");
  fs.writeFileSync(
    path.join(work, "receipt.json"),
    JSON.stringify(
      {
        status: "verified",
        report: options.output,
        sha256: hash(options.output),
        finished: report.finished
      },
      null,
      2
    ) + "\n"
  );
  console.log("Verified report", options.output, hash(options.output));
} catch (error) {
  fs.writeFileSync(
    path.join(work, "failed.json"),
    JSON.stringify(
      { status: "failed", error: String(error), finished: new Date().toISOString() },
      null,
      2
    ) + "\n"
  );
  throw error;
} finally {
  if (!options.keep && fs.existsSync(path.join(work, "receipt.json"))) {
    fs.rmSync(work, { recursive: true, force: true });
  } else {
    console.log("Retained artifacts", work);
  }
}
