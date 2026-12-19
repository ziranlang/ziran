import { buildSync } from "esbuild";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium, type Browser, type Page } from "playwright-core";
import { comparePixels, type PixelComparison } from "../lib/pixels.ts";
import {
  artifacts,
  batches,
  revision,
  sha256,
  statistics,
  version,
  type Stats
} from "../lib/report.ts";
import { serve } from "../lib/server.ts";

const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
const pairs = 4,
  warmups = 2,
  samples = 5;
const smoke = process.argv.includes("--parity-only");
const dest = process.argv.indexOf("--json");
if (dest >= 0 && !process.argv[dest + 1]) {
  throw Error("--json needs an output file");
}
const output =
  dest >= 0
    ? path.resolve(process.argv[dest + 1])
    : path.join(os.tmpdir(), "three-benchmarks.json");

interface Step {
  name: string;
  work: string;
  /** Click position as fractions of the canvas box, from its top-left corner. */
  at: [number, number];
  until: string;
}

interface Manifest {
  title: string;
  canvas: { width: number; height: number };
  /** DOM state that marks the first rendered frame. */
  ready: string;
  steps: Step[];
  /** DOM state that marks the frozen end pose used for pixel parity. */
  freeze: string;
  frames: { id: string; from: number; to: number };
  pixelTolerance: number;
}

type Runtime = "react" | "zx";
type App = string;

// Adding an application means adding app-<name>.tsx with its checkpoints in
// app-<name>.json. Both are picked up in name order, nothing else changes.
const apps = fs
  .readdirSync(here)
  .filter((file) => /^app-.+\.json$/.test(file))
  .sort()
  .map((file) => ({
    name: file.slice(4, -5) as App,
    manifest: JSON.parse(fs.readFileSync(path.join(here, file), "utf8")) as Manifest
  }));
if (!apps.length) {
  throw Error("no app-*.json manifests found");
}

const imports = [
  ["react", "react"],
  ["@react-three/fiber", "three/fiber"],
  ["three", "three/three"]
];

function toSdk(source: string, modules: string) {
  let out = source;
  for (const [spec, target] of imports) {
    if (source.split(`from "${spec}"`).length > 2) {
      throw Error(`Unexpected ${spec} import count`);
    }
    out = out.replace(`from "${spec}"`, `from "${modules}/${target}"`);
  }
  return out;
}

function toNpm(source: string, modules: string) {
  let out = source;
  for (const [spec, target] of imports) {
    out = out.replace(`from "${modules}/${target}"`, `from "${spec}"`);
  }
  return out;
}

function build(app: App, manifest: Manifest, tmp: string, assets: Map<string, Buffer>) {
  const dir = path.join(tmp, app);
  fs.mkdirSync(dir);
  const file = path.join(here, `app-${app}.tsx`);
  const original = fs.readFileSync(file, "utf8");
  const modules = path.relative(dir, path.join(root, "modules"));
  const zx = toSdk(original, modules);
  if (toNpm(zx, modules) !== original) {
    throw Error(`Unexpected source changes in ${file}`);
  }
  fs.writeFileSync(path.join(dir, "app.tsx"), zx);
  const harness = (name: string, runtime: string, fixture: string) =>
    fs
      .readFileSync(path.join(here, "harness", `${name}-main.tsx`), "utf8")
      .replace("__RUNTIME__", runtime)
      .replace("__APP__", fixture);
  fs.writeFileSync(
    path.join(dir, "main.tsx"),
    harness("ziran", `${modules}/react`, "./app")
  );
  execFileSync(
    path.join(root, "ziran"),
    [
      "build",
      path.join(dir, "main.tsx"),
      "--target",
      "web",
      "-o",
      path.join(dir, "zx")
    ],
    { cwd: root, stdio: "inherit" }
  );
  buildSync({
    stdin: {
      contents: harness("react", "react-dom/client", file),
      resolveDir: root,
      loader: "tsx"
    },
    nodePaths: [path.join(root, "node_modules")],
    bundle: true,
    minify: true,
    jsx: "automatic",
    format: "iife",
    target: "es2022",
    legalComments: "none",
    define: { "process.env.NODE_ENV": '"production"' },
    outfile: path.join(dir, "react.js")
  });
  fs.writeFileSync(
    path.join(dir, "react.html"),
    '<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Benchmark</title><style>body{margin:0}</style><body><div id="root"></div><script src="react.js"></script></body></html>'
  );
  return {
    app,
    title: manifest.title,
    sha256: sha256(original),
    zx: artifacts(
      dir,
      ["zx.html", "zx.js", "zx-web.zx", "zx.wasm", "zx-native-module.mjs"],
      assets
    ),
    react: artifacts(dir, ["react.html", "react.js"], assets)
  };
}

// Timestamps, inside the page, the first mutation checkpoint at which each
// requested outcome holds, and every frame number the counter reports. The
// app state machine is identical on both runtimes; only the timing differs.
// Manifest expressions name DOM helpers that exist only inside the page probe.
function dom(expression: string) {
  return `(() => {
    const id = key => document.getElementById(key);
    const text = key => id(key)?.textContent || '';
    return !!(${expression});
  })()`;
}

function probe(manifest: Manifest) {
  const frames = manifest.frames;
  return `(() => {
    const id = key => document.getElementById(key);
    const text = key => id(key)?.textContent || '';
    const tests = [() => (${manifest.ready}),${manifest.steps
      .map((s) => `() => (${s.until})`)
      .join(",")}];
    const times = window.timings = [];
    window.frameTimes = {};
    let seen = 0, index = 0, start = 0;
    const observer = new MutationObserver(() => {
      const n = Number(text('${frames.id}').replace(/[^0-9]/g, '')) || 0;
      if (n > seen) {
        seen = n;
        window.frameTimes[n] = performance.now();
      }
      if (start !== null && tests[index]()) {
        times.push(performance.now() - start);
        start = null;
      }
    });
    observer.observe(document, { childList: true, subtree: true, characterData: true });
    window.arm = i => {
      if (times.length !== i || tests[i]()) throw Error('Invalid initial state for step ' + i);
      index = i;
      // The web scene canvas preventDefaults pointerdown, which suppresses
      // the derived click; pointerup precedes the click handler on every
      // runtime, so the raycast, state update and DOM reflection stay inside
      // the interval.
      window.addEventListener('pointerup', () => { start = performance.now(); }, { capture: true, once: true });
    };

  })()`;
}

interface Visit {
  /** Startup, then one duration per step, in page order. */
  times: number[];
  /** Milliseconds per observed frame-counter interval across the manifest's
   *  sample window: the app's render cadence as seen from the page, not the
   *  compositor's presented frame rate. */
  perFrame: number;
  state: string;
  canvas: { x: number; y: number; width: number; height: number };
  shot: Buffer | null;
}

async function measure(
  page: Page,
  url: string,
  manifest: Manifest,
  snapshot: boolean
): Promise<Visit> {
  const errors: string[] = [];
  page.setDefaultTimeout(20000);
  page.on("pageerror", (e) => errors.push(e.message));

  await page.addInitScript({ content: probe(manifest) });
  let step = "load";
  try {
    await page.goto(url);
    await page.waitForFunction("window.timings.length === 1");
    const canvas = page.locator("canvas").first();
    const box = await canvas.boundingBox();
    if (!box) {
      throw Error("missing canvas");
    }
    for (const [i, s] of manifest.steps.entries()) {
      step = s.name;
      await page.evaluate(`window.arm(${i + 1})`);
      await page.mouse.click(box.x + box.width * s.at[0], box.y + box.height * s.at[1]);
      await page.waitForFunction(`window.timings.length === ${i + 2}`);
    }
    step = "freeze";
    // The freeze is a parity precondition, not a measured interval: the app
    // itself stops at the manifest frame, whenever that lands on this runtime.
    await page.waitForFunction(dom(manifest.freeze));
    const frameTimes = (await page.evaluate("window.frameTimes")) as Record<
      string,
      number
    >;
    // Mutation batches can skip frame numbers; measure across the recorded
    // frames inside the window instead of requiring both endpoints.
    const sampled = Object.entries(frameTimes)
      .map(([n, at]) => ({ n: Number(n), at }))
      .filter((f) => f.n >= manifest.frames.from && f.n <= manifest.frames.to)
      .sort((a, b) => a.n - b.n);
    if (sampled.length < 2 || sampled[sampled.length - 1].at <= sampled[0].at) {
      throw Error(
        `missing frame samples at ${manifest.frames.from}..${manifest.frames.to}: captured=${Object.keys(frameTimes).join(",") || "(none)"}`
      );
    }
    if (errors.length) {
      throw Error(errors.join("\n"));
    }
    const times = (await page.evaluate("window.timings")) as number[];
    if (times.some((t) => !Number.isFinite(t) || t <= 0)) {
      throw Error("Invalid measurement");
    }
    const state =
      ((await page.evaluate("document.getElementById('root')?.innerText")) as string) ??
      "";
    const shot = snapshot ? await canvas.screenshot() : null;
    return {
      times,
      perFrame:
        (sampled[sampled.length - 1].at - sampled[0].at) /
        (sampled[sampled.length - 1].n - sampled[0].n),
      state,
      canvas: { x: box.x, y: box.y, width: box.width, height: box.height },
      shot
    };
  } catch (error) {
    const info = await page.evaluate(() => document.body.innerText.slice(0, 240));
    throw Error(`${url} ${step}: ${error} ${errors.join(",")} ${JSON.stringify(info)}`);
  } finally {
    await page.close();
  }
}

interface ParityResult {
  state: boolean;
  reactCanvas: { width: number; height: number };
  zxCanvas: { width: number; height: number };
  pixels: PixelComparison | null;
  tolerance: number;
  pass: boolean;
}

async function run(tmp: string) {
  execFileSync(path.join(root, "node_modules/.bin/tsc"), [
    "-p",
    path.join(here, "tsconfig.ziran.json"),
    "--noEmit"
  ]);
  const assets = new Map<string, Buffer>();
  const bundles = apps.map(({ name, manifest }) => build(name, manifest, tmp, assets));
  const config = path.join(tmp, "tsconfig.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      extends: path.join(here, "tsconfig.json"),
      compilerOptions: {
        paths: {
          react: [path.join(root, "node_modules/@types/react")],
          "react/*": [path.join(root, "node_modules/@types/react/*")]
        }
      },
      include: [path.join(here, "app-*.tsx")]
    })
  );
  execFileSync(path.join(root, "node_modules/.bin/tsc"), ["-p", config], {
    cwd: root,
    stdio: "inherit"
  });
  const httpServer = await serve(assets);
  const browser = await chromium.launch({
    executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
  });
  try {
    // The web runtime renders through one full-viewport scene canvas, so the
    // page is exactly the manifest canvas box on both runtimes: the ZX canvas
    // box then matches the React three.js canvas and the manifest.
    const viewport = {
      width: Math.max(...apps.map((a) => a.manifest.canvas.width)),
      height: Math.max(...apps.map((a) => a.manifest.canvas.height))
    };
    const newPage = () => browser.newPage({ viewport, deviceScaleFactor: 1 });
    interface Row {
      group: string;
      name: string;
      work: string;
    }
    const workloads = apps.flatMap(({ name, manifest }) => {
      const rows: Row[] = [
        {
          group: "Startup",
          name: `Load ${name}`,
          work: "Navigation start to the first rendered frame"
        },
        ...manifest.steps.map((s) => ({
          group: manifest.title,
          name: s.name,
          work: s.work
        })),
        {
          group: "Frames",
          name: `Animate ${name}`,
          work: `DOM frame-counter interval over frames ${manifest.frames.from}-${manifest.frames.to}`
        }
      ];
      return rows.map((row) => ({
        app: name,
        ...row,
        react: batches(pairs),
        zx: batches(pairs)
      }));
    });
    const report = {
      measured: new Date().toISOString(),
      pairs,
      warmups,
      samples,
      cpu: os.cpus()[0].model,
      system: `${os.type()} ${os.release()} ${os.arch()}`,
      chromium: browser.version(),
      viewport,
      ziran: revision(root),
      module: revision(path.join(root, "modules/three")),
      runtimes: {
        react: version(root, "react"),
        reactDOM: version(root, "react-dom"),
        three: version(root, "three"),
        fiber: version(root, "@react-three/fiber"),
        esbuild: version(root, "esbuild"),
        playwright: version(root, "playwright-core"),
        node: process.version
      },
      bundles,
      workloads
    };
    const order: Runtime[] = ["react", "zx"];
    const parity = new Map<App, { react?: Visit; zx?: Visit }>();
    for (let p = 0; p < (smoke ? 1 : pairs); p++) {
      for (const { name, manifest } of apps) {
        const group = workloads.filter((w) => w.app === name);
        for (let i = 0; i < (smoke ? 1 : warmups + samples); i++) {
          for (const runtime of (p + i) % 2 ? [...order].reverse() : order) {
            const snapshot = p === 0 && i === 0;
            const visit = await measure(
              await newPage(),
              `http://127.0.0.1:${httpServer.port}/${name}/${runtime}.html`,
              manifest,
              snapshot
            );
            if (snapshot) {
              const slot = parity.get(name) ?? {};
              slot[runtime] = visit;
              parity.set(name, slot);
            }
            if (i >= warmups) {
              visit.times.forEach((t, j) =>
                group[j][runtime][p].ms.push(Number(t.toFixed(4)))
              );
              const frames = group[group.length - 1];
              frames[runtime][p].ms.push(Number(visit.perFrame.toFixed(4)));
            }
          }
        }
        console.log(
          `Pair ${p + 1} · ${name} · ${group.length} outcomes verified on both runtimes`
        );
      }
    }
    const parityResults: Record<App, ParityResult> = {};
    for (const { name, manifest } of apps) {
      const slots = parity.get(name);
      const react = slots?.react;
      const zx = slots?.zx;
      if (!react?.shot || !zx?.shot) {
        throw Error(`missing parity screenshots for ${name}`);
      }
      const pixels = await comparePixels(
        browser,
        zx.shot,
        react.shot,
        manifest.pixelTolerance
      );
      const state = react.state === zx.state;
      const sized =
        react.canvas.width === zx.canvas.width &&
        react.canvas.height === zx.canvas.height &&
        react.canvas.width === manifest.canvas.width &&
        react.canvas.height === manifest.canvas.height;
      const result: ParityResult = {
        state,
        reactCanvas: { width: react.canvas.width, height: react.canvas.height },
        zxCanvas: { width: zx.canvas.width, height: zx.canvas.height },
        pixels,
        tolerance: manifest.pixelTolerance,
        pass: state && sized && pixels.within >= 0.99
      };
      parityResults[name] = result;
      console.log(
        `Parity · ${name} · state ${state ? "OK" : "FAIL"} · canvas ${sized ? "OK" : "FAIL"} · pixels ${(100 * pixels.within).toFixed(2)}% within ${manifest.pixelTolerance} (max ${pixels.maxDiff}) · ${result.pass ? "OK" : "FAIL"}`
      );
      if (!result.pass) {
        throw Error(`parity check failed for ${name}`);
      }
    }
    if (smoke) {
      return;
    }
    const summary = workloads.map((w) => {
      const collect = (runtime: Runtime) => w[runtime].flatMap((b) => b.ms);
      const react = statistics(collect("react"));
      const zx = statistics(collect("zx"));
      return {
        group: w.group,
        name: w.name,
        work: w.work,
        react,
        zx,
        reactToZx: react.median / zx.median
      };
    });
    for (const row of summary) {
      const display = (stats: Stats) =>
        `${stats.median.toFixed(2)} ms (p95 ${stats.p95.toFixed(2)} ms)`;
      console.log(
        `${row.group} · ${row.name} · React ${display(row.react)} · Ziran ${display(row.zx)}`
      );
    }
    const wins = summary.filter((row) => row.reactToZx > 1).length;
    const losses = summary.filter((row) => row.reactToZx < 1).length;
    console.log(
      `Lower medians · Ziran ${wins} · React ${losses} · Tied ${summary.length - wins - losses}`
    );
    fs.writeFileSync(
      output,
      JSON.stringify({ ...report, parity: parityResults, summary }, null, 2).concat(
        String.fromCharCode(10)
      )
    );
    console.log(output);
  } finally {
    await browser.close();
    httpServer.close();
  }
}

// Resolve symlinks: the import specifiers are computed relative to this
// folder while the compiler resolves them from the real path.
const tmp = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), "three-bench-")));
try {
  await run(tmp);
} finally {
  fs.rmSync(tmp, { recursive: true, force: true });
}
