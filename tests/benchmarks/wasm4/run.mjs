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
const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-wasm4-"));
const version = "2.7.1";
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

function build() {
  const run = (command, ...args) =>
    execFileSync(command, args, { cwd: work, stdio: "inherit" });
  run(
    "npm",
    "install",
    "--no-fund",
    "--no-audit",
    "--prefer-offline",
    `wasm4@${version}`
  );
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
  execFileSync(
    "./ziran",
    [
      "build",
      path.join(here, "bench.ts"),
      "--target",
      "zx",
      "-o",
      path.join(work, "bench.zx")
    ],
    { cwd: root, stdio: "inherit" }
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
    window.cart = {draw:runtime.export(id,'batch'), reset:runtime.export(id,'clear'),checksum:runtime.export(id,'check')};`
    },
    format: "esm",
    bundle: true,
    write: false
  }).outputFiles[0].text;
}

async function measure(runtime, script) {
  const browser = await chromium.launch({
    executablePath: process.env.CHROMIUM || "/usr/bin/chromium",
    headless: true
  });
  try {
    const page = await browser.newPage();
    page.on("pageerror", (error) => console.error(error.message));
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
    const results = await page.evaluate((count) => {
      if (!crossOriginIsolated) {
        throw Error("High resolution timing requires cross-origin isolation");
      }
      const { draw, reset, checksum } = window.cart;
      const batches = [];
      for (let task = 0; task < count; task++) {
        const ms = [],
          hashes = [];
        for (let seed = 0; seed < 7; seed++) {
          reset();
          const start = performance.now();
          draw(task, seed);
          const elapsed = performance.now() - start;
          if (seed >= 2) {
            ms.push(elapsed);
          }
          hashes.push(checksum() >>> 0);
        }
        batches.push({ ms, hashes });
      }
      return batches;
    }, workloads.length);
    return { results, version: browser.version() };
  } finally {
    await browser.close();
  }
}

try {
  if (process.argv.length !== 4 || process.argv[2] !== "--output") {
    throw Error("Expected --output FILE");
  }
  const script = build();
  const report = {
    measured: new Date().toISOString(),
    cpu: os.cpus()[0].model,
    system: `${os.type()} ${os.release()}`,
    pairs: 4,
    samples: 5,
    warmups: 2,
    ziran: revision(root, ["src", "ziran", "Makefile"]),
    module: revision(path.join(root, "modules/wasm4"), ["."]),
    wasm4: version,
    sha256: {
      "cart.c": hash(path.join(work, "cart.c")),
      "cart.wasm": hash(path.join(work, "cart.wasm")),
      "bench.zx": hash(path.join(work, "bench.zx")),
      "zx-browser.js": createHash("sha256").update(script).digest("hex")
    },
    workloads
  };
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
  fs.writeFileSync(process.argv[3], JSON.stringify(report, null, 2) + "\n");
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
