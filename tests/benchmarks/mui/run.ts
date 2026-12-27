import { buildSync } from "esbuild";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium, type Page } from "playwright-core";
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
type Runtime = "zx" | "mui";
const pairs = 4,
  warmups = 2,
  samples = 5;
const smoke = process.argv.includes("--parity-only");
const buildOnly = process.argv.includes("--build-only");
const dest = process.argv.indexOf("--json");
if (dest >= 0 && !process.argv[dest + 1]) {
  throw Error("--json needs an output file");
}
const output =
  dest >= 0
    ? path.resolve(process.argv[dest + 1])
    : path.join(os.tmpdir(), "mui-benchmarks.json");
const viewport = { width: 1280, height: 900 };

interface Manifest {
  /** Optional shared source outside this folder, relative to it. */
  source?: string;
  /** The source imports the SDK packages by name; the runner reverts them for React. */
  staged?: boolean;
  /** Local stylesheet imported by this fixture on both runtimes. */
  stylesheet?: string;
  /** Export name when the source does not export `App`. */
  export?: string;
  ready: string;
  steps: Step[];
}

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

const assets = new Map<string, Buffer>();

function build(app: App, manifest: Manifest, tmp: string) {
  const dir = path.join(tmp, app);
  fs.mkdirSync(dir);
  const file = manifest.source
    ? path.resolve(here, manifest.source)
    : path.join(here, `app-${app}.tsx`);
  const original = fs.readFileSync(file, "utf8");
  const styles = manifest.stylesheet;
  if (styles) {
    if (
      path.basename(styles) !== styles ||
      !original.includes(`import "./${styles}"`)
    ) {
      throw Error(`Unexpected stylesheet in ${file}`);
    }
    fs.symlinkSync(path.join(path.dirname(file), styles), path.join(dir, styles));
    // Type-check only the stylesheet staged for this npm fixture.
    fs.writeFileSync(path.join(dir, `${styles}.d.ts`), "export {};\n");
  }
  const modules = path.relative(dir, path.join(root, "modules"));
  // A staged source may also import the modules relative to its own folder.
  const local = path.relative(path.dirname(file), path.join(root, "modules"));
  // Each SDK module is reachable through the npm name or the ziran package
  // name; both rewrite to the same module path and both forms reverse exactly.
  const imports: Array<[string, string, string]> = [
    ["react", "ziran/react", "react"],
    ["@mui/material", "ziran/mui/material", "mui/material"]
  ];
  // npm-first sources are staged for the compiler; staged sources are reverted
  // for the npm bundle. Both substitutions must reverse exactly.
  const stage = (text: string) => {
    let out = text;
    for (const [spec, pkg, target] of imports) {
      const found = [`from "${spec}"`, `from "${pkg}"`].filter((form) =>
        text.includes(form)
      );
      if (found.length !== 1 || text.split(found[0]).length !== 2) {
        throw Error(`Unexpected ${spec} import in ${file}`);
      }
      out = out.replace(found[0], `from "${modules}/${target}"`);
    }
    return out;
  };
  const revert = (text: string) => {
    let out = text;
    for (const [spec, pkg, target] of imports) {
      for (const form of [
        `from "${modules}/${target}"`,
        `from "${local}/${target}"`,
        `from "${pkg}"`
      ]) {
        if (text.split(form).length === 2) {
          out = out.replace(form, `from "${spec}"`);
        }
      }
    }
    return out;
  };
  const reactSource = manifest.staged ? revert(original) : original;
  const zxSource = stage(reactSource);
  if (revert(zxSource) !== reactSource) {
    throw Error(`Unexpected source changes in ${file}`);
  }
  const reactFile = path.join(dir, "react-app.tsx");
  fs.writeFileSync(reactFile, reactSource);
  fs.writeFileSync(path.join(dir, "app.tsx"), zxSource);
  const exportName = manifest.export ?? "App";
  const harness = (name: string, runtime: string, fixture: string) =>
    fs
      .readFileSync(path.join(here, "harness", `${name}-main.tsx`), "utf8")
      .replace("__RUNTIME__", runtime)
      .replace("__APP__", fixture)
      .replace(
        "{ App }",
        exportName === "App" ? "{ App }" : `{ ${exportName} as App }`
      );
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
      contents: harness("react", "react-dom/client", reactFile),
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
    outfile: path.join(dir, "mui.js")
  });
  const muiFiles = ["mui.html", "mui.js"];
  if (styles) {
    muiFiles.push("mui.css");
  }
  const link = styles ? '<link rel="stylesheet" href="mui.css">' : "";
  fs.writeFileSync(
    path.join(dir, "mui.html"),
    `<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Benchmark</title>${link}<body><div id="root"></div><script src="mui.js"></script></body></html>`
  );
  const zxFiles = fs.readdirSync(dir).filter((file) => /^zx[.-]/.test(file));
  return {
    app,
    sha256: sha256(original),
    ...(styles
      ? { stylesheetSha256: sha256(fs.readFileSync(path.join(dir, styles))) }
      : {}),
    zx: artifacts(dir, zxFiles, assets),
    mui: artifacts(dir, muiFiles, assets)
  };
}

// Keep the assertions independent of component internals. In particular, a native
// input changing value or a ripple starting cannot satisfy the controlled form.
interface Step {
  name: string;
  work: string;
  target: string;
  until: string;
  key?: string;
  index?: number;
}

// Timestamp the first mutation checkpoint at which the specified outcome holds.
// Capture events in the browser so automation and locator waits stay outside it.
function probe(manifest: Manifest) {
  return `(() => {
    const id = key => document.getElementById(key);
    const text = key => id(key)?.textContent || '';
    const rows = () => Array.from(document.querySelectorAll('#data-list > [id^=row-]'));
    const tests = [() => ${manifest.staged ? "" : `!!id('bench-ready') && `}(${manifest.ready}),${manifest.steps.map((s) => `()=>(${s.until})`).join(",")}];
    const times = window.timings = [];
    let index = 0, start = 0;
    const observer = new MutationObserver(() => {
      if (start !== null && tests[index]()) {
        times.push(performance.now() - start);
        start = null;
      }
    });
    observer.observe(document,{childList:true,subtree:true,characterData:true,attributeFilter:["aria-label"]});
    window.arm = (i,type) => {
      if (times.length !== i || tests[i]()) throw Error('Invalid initial state for step ' + i);
      index = i;
      window.addEventListener(type,()=>{start=performance.now()}, {capture:true,once:true});
    };
  })()`;
}

async function measure(page: Page, url: string, manifest: Manifest) {
  const errors: string[] = [];
  page.setDefaultTimeout(5000);
  page.on("pageerror", (e) => errors.push(e.message));
  await page.addInitScript({ content: probe(manifest) });
  let step = "load";
  try {
    await page.goto(url);
    await page.waitForFunction("window.timings.length === 1");
    for (const [i, s] of manifest.steps.entries()) {
      step = s.name;
      const target = page.locator(s.target).nth(s.index ?? 0);
      if (s.key) {
        await target.focus();
      }
      await page.evaluate(`window.arm(${i + 1},'${s.key ? "keydown" : "click"}')`);
      if (s.key) {
        await page.keyboard.press(s.key);
      } else {
        await target.evaluate((node: HTMLElement) => node.click());
      }
      await page.waitForFunction(`window.timings.length === ${i + 2}`);
    }
    if (errors.length) {
      throw Error(errors.join("\n"));
    }
    const times = (await page.evaluate("window.timings")) as number[];
    if (times.some((t) => !Number.isFinite(t) || t <= 0)) {
      throw Error("Invalid measurement");
    }
    return times;
  } catch (error) {
    const info = await page.evaluate(() => [
      document.body.innerText.slice(0, 240),
      Array.from(document.querySelectorAll("input"), (n) => [n.id, n.type, n.value])
    ]);
    throw Error(`${url} ${step}: ${error} ${errors.join(",")} ${JSON.stringify(info)}`);
  } finally {
    await page.close();
  }
}

async function run(tmp: string) {
  execFileSync(
    path.join(root, "node_modules/.bin/tsc"),
    ["-p", path.join(here, "tsconfig.ziran.json"), "--noEmit"],
    { cwd: root, stdio: "inherit" }
  );
  const bundles = apps.map(({ name, manifest }) => build(name, manifest, tmp));
  // Resolve the staged production sources against the SDK's pinned packages.
  const config = path.join(tmp, "tsconfig.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      extends: path.join(here, "tsconfig.json"),
      compilerOptions: {
        paths: {
          react: [path.join(root, "node_modules/@types/react")],
          "react/*": [path.join(root, "node_modules/@types/react/*")],
          "@mui/material": [path.join(root, "node_modules/@mui/material")]
        }
      },
      include: ["*/react-app.tsx"]
    })
  );
  execFileSync(path.join(root, "node_modules/.bin/tsc"), ["-p", config], {
    cwd: root,
    stdio: "inherit"
  });
  if (buildOnly) {
    console.log(`${apps.length} builds and both type-checks passed`);
    return;
  }
  const httpServer = await serve(assets);
  try {
    const address = { port: httpServer.port };
    const browser = await chromium.launch({
      executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
    });
    try {
      const workloads = apps.flatMap(({ name, manifest }) =>
        [
          {
            name: `Load ${name}`,
            work: "Navigation start to the complete initial DOM"
          },
          ...manifest.steps
        ].map(({ name: row, work }, i) => ({
          app: name,
          group: i ? name[0].toUpperCase() + name.slice(1) : "Startup",
          name: row,
          work,
          zx: batches(pairs),
          mui: batches(pairs)
        }))
      );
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
        module: revision(path.join(root, "modules/mui")),
        runtimes: {
          react: version(root, "react"),
          reactDOM: version(root, "react-dom"),
          material: version(root, "@mui/material"),
          emotion: version(root, "@emotion/react"),
          esbuild: version(root, "esbuild"),
          playwright: version(root, "playwright-core"),
          node: process.version
        },
        compiler: {
          sha256: sha256(fs.readFileSync(path.join(root, "build/ziran-compile"))),
          bytes: fs.statSync(path.join(root, "build/ziran-compile")).size
        },
        bundles,
        workloads
      };
      const order: Runtime[] = ["mui", "zx"];
      for (let p = 0; p < (smoke ? 1 : pairs); p++) {
        for (const { name, manifest } of apps) {
          const group = workloads.filter((w) => w.app === name);
          for (let i = 0; i < (smoke ? 1 : warmups + samples); i++) {
            for (const runtime of (p + i) % 2 ? [...order].reverse() : order) {
              const times = await measure(
                await browser.newPage({ viewport }),
                `http://127.0.0.1:${address.port}/${name}/${runtime}.html`,
                manifest
              );
              if (i >= warmups) {
                times.forEach((t, j) =>
                  group[j][runtime][p].ms.push(Number(t.toFixed(4)))
                );
              }
            }
          }
          console.log(
            `Pair ${p + 1} · ${name} · ${group.length} outcomes verified on both runtimes`
          );
        }
      }
      if (smoke) {
        return;
      }
      const summary = workloads.map((w) => {
        const collect = (runtime: Runtime) => w[runtime].flatMap((b) => b.ms);
        const mui = statistics(collect("mui"));
        const zx = statistics(collect("zx"));
        return {
          group: w.group,
          name: w.name,
          work: w.work,
          mui,
          zx,
          muiToZx: mui.median / zx.median
        };
      });
      for (const row of summary) {
        const display = (stats: Stats) =>
          `${stats.median.toFixed(2)} ms (p95 ${stats.p95.toFixed(2)} ms)`;
        console.log(
          `${row.group} · ${row.name} · React ${display(row.mui)} · Ziran ${display(row.zx)}`
        );
      }
      const wins = summary.filter((row) => row.muiToZx > 1).length;
      const losses = summary.filter((row) => row.muiToZx < 1).length;
      console.log(
        `Lower medians · Ziran ${wins} · React ${losses} · Tied ${summary.length - wins - losses}`
      );
      fs.writeFileSync(output, JSON.stringify({ ...report, summary }, null, 2) + "\n");
      console.log(output);
    } finally {
      await browser.close();
    }
  } finally {
    httpServer.close();
  }
}

// Resolve symlinks: the import specifiers are computed relative to this
// folder while the compiler resolves them from the real path.
const tmp = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), "mui-bench-")));
try {
  await run(tmp);
} finally {
  fs.rmSync(tmp, { recursive: true, force: true });
}
