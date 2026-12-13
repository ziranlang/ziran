import { buildSync } from "esbuild";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { gzipSync } from "node:zlib";
import { chromium, type Page } from "playwright-core";

const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
const apps = ["showcase", "counter", "form", "list", "shell", "dashboard"] as const;
type App = (typeof apps)[number];
type Runtime = "zx" | "mui";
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
    : path.join(os.tmpdir(), "mui-benchmarks.json");
const viewport = { width: 1280, height: 900 };
const hash = (source: string | Buffer) =>
  createHash("sha256").update(source).digest("hex");

function revision(folder: string) {
  const git = (...args: string[]) =>
    execFileSync("git", args, { cwd: folder, encoding: "utf8" }).trim();
  return {
    base: git("rev-parse", "HEAD"),
    modified: !!git("status", "--porcelain", "--untracked-files=no")
  };
}

function version(name: string) {
  return JSON.parse(
    fs.readFileSync(path.join(root, "node_modules", name, "package.json"), "utf8")
  ).version;
}

const assets = new Map<string, Buffer>();

function artifacts(dir: string, files: string[]) {
  return files.map((file) => {
    const bytes = fs.readFileSync(path.join(dir, file));
    assets.set(`/${path.basename(dir)}/${file}`, bytes);
    return {
      file,
      bytes: bytes.length,
      gzip: gzipSync(bytes, { level: 9 }).length,
      sha256: hash(bytes)
    };
  });
}

function build(app: App, tmp: string) {
  const dir = path.join(tmp, app);
  fs.mkdirSync(dir);
  const file =
    app === "showcase"
      ? path.join(root, "examples/material-gallery/showcase.tsx")
      : path.join(here, `app-${app}.tsx`);
  const original = fs.readFileSync(file, "utf8");
  const source =
    app === "showcase"
      ? original
          .replace('from "../../modules/react"', 'from "react"')
          .replace('from "../../modules/mui/material"', 'from "@mui/material"')
      : original;
  const reactFile = path.join(dir, "react-app.tsx");
  fs.writeFileSync(reactFile, source);
  const modules = path.relative(dir, path.join(root, "modules"));
  const imports = [
    ["react", `${modules}/react`],
    ["@mui/material", `${modules}/mui/material`]
  ];
  let zx = source;
  for (const [spec, target] of imports) {
    if (source.split(`from "${spec}"`).length !== 2) {
      throw Error(`Unexpected ${spec} import in ${file}`);
    }
    zx = zx.replace(`from "${spec}"`, `from "${target}"`);
  }
  if (
    imports.reduce(
      (s, [spec, target]) => s.replace(`from "${target}"`, `from "${spec}"`),
      zx
    ) !== source
  ) {
    throw Error(`Unexpected source changes in ${file}`);
  }
  fs.writeFileSync(path.join(dir, "app.tsx"), zx);
  const harness = (name: string, runtime: string, fixture: string) =>
    fs
      .readFileSync(path.join(here, "harness", `${name}-main.tsx`), "utf8")
      .replace("__RUNTIME__", runtime)
      .replace("__APP__", fixture)
      .replace("{ App }", app === "showcase" ? "{ Showcase as App }" : "{ App }");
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
  fs.writeFileSync(
    path.join(dir, "mui.html"),
    '<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Benchmark</title><body><div id="root"></div><script src="mui.js"></script></body></html>'
  );
  return {
    app,
    sha256: hash(original),
    zx: artifacts(dir, ["zx.html", "zx.js", "zx-web.zx"]),
    mui: artifacts(dir, ["mui.html", "mui.js"])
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

const steps: Record<App, Step[]> = {
  showcase: [
    {
      name: "Add to cart",
      work: "Update the item count in the live demo",
      target: ".cart-actions button",
      index: 1,
      until: `document.querySelector('.cart-actions output')?.textContent==='1 item in cart'`
    },
    {
      name: "Show the cart table",
      work: "Replace the buttons with both summary rows",
      target: "[role=tab]",
      index: 2,
      until: `document.querySelectorAll('.sample-body tr').length===2 && document.querySelector('.sample-body tr:last-child td:last-child')?.textContent==='1'`
    },
    {
      name: "Show the cart alert",
      work: "Display the success message for the current cart",
      target: "[role=tab]",
      index: 3,
      until: `document.querySelector('.sample-body')?.textContent.includes('Your cart is ready.')`
    },
    {
      name: "Play music",
      work: "Toggle the player control to Pause",
      target: '[aria-label="Play music"]',
      until: `!!document.querySelector('[aria-label="Pause music"]')`
    },
    {
      name: "Adjust the volume",
      work: "Move the slider and update the volume chip",
      target: "input[type=range]",
      key: "ArrowRight",
      until: `document.querySelector('.volume-label')?.textContent.includes('66%')`
    }
  ],
  counter: [
    {
      name: "Increment a counter",
      work: "Update the count from zero to one",
      target: "#btn-count",
      until: `text('count-view') === '1'`
    },
    {
      name: "Update 40 chips",
      work: "Change every chip from Fresh to Aging",
      target: "#btn-tick",
      until: `text('tick-view') === 'Aging' && Array.from({length:40},(_,i)=>text('tick-chip-'+i)).every((v,i)=>v==='Cell '+i+': Aging')`
    }
  ],
  form: [
    {
      name: "Type a character",
      work: "Reflect the name in the form summary",
      target: "#input-name",
      key: "a",
      until: `text('form-summary').startsWith('a -')`
    },
    {
      name: "Validate email",
      work: "Display a helper message for an invalid address",
      target: "#input-email",
      key: "b",
      until: `text('form-summary').includes(' - b -') && text('form').includes('Email needs an @')`
    },
    {
      name: "Check a box",
      work: "Mark the task as done",
      target: "input[type=checkbox]",
      until: `text('form-summary').includes(' - done -')`
    },
    {
      name: "Toggle a switch",
      work: "Unsubscribe and update the summary",
      target: "input[type=checkbox], input[role=switch]",
      index: 1,
      until: `text('form-summary').includes(' - unsubscribed -')`
    },
    {
      name: "Select a radio button",
      work: "Change size from medium to large",
      target: "input[type=radio][value=l]",
      until: `text('form-summary').includes('size l')`
    },
    {
      name: "Move a slider",
      work: "Increase volume from 50 to 55 with the keyboard",
      target: "input[type=range]",
      key: "ArrowRight",
      until: `text('form-summary').includes('volume 55')`
    }
  ],
  list: [
    {
      name: "Rotate statuses",
      work: "Change the status chips on all 60 rows",
      target: "#btn-rotate",
      until: `Array.from({length:60},(_,i)=>text('status-'+i)).every((v,i)=>v===['Aging','Old','Fresh'][i%3])`
    },
    {
      name: "Reverse a list",
      work: "Reverse the order of 60 keyed rows",
      target: "#btn-reverse",
      until: `rows().length===60 && rows().every((n,i)=>n.id==='row-'+(59-i))`
    },
    {
      name: "Filter completed rows",
      work: "Remove 20 of 60 items",
      target: "#btn-filter",
      until: `rows().length===40 && rows().every(n=>Number(n.id.slice(4))%3!==0)`
    },
    {
      name: "Restore the list",
      work: "Show all 60 rows again",
      target: "#btn-filter",
      until: `rows().length===60 && rows()[59].id==='row-0'`
    },
    {
      name: "Grow to 240 rows",
      work: "Append 180 items to the reversed list",
      target: "#btn-240",
      until: `rows().length===240 && rows()[0].id==='row-239'`
    },
    {
      name: "Grow to 480 rows",
      work: "Append 240 more items to the reversed list",
      target: "#btn-480",
      until: `rows().length===480 && rows()[0].id==='row-479'`
    }
  ],
  shell: [
    {
      name: "Change tabs",
      work: "Replace three overview cards with eight members",
      target: "#tab-members",
      until: `text('panel-view')==='Members panel' && !!text('member-7')`
    },
    {
      name: "Expand the guide",
      work: "Update the controlled accordion content",
      target: "#btn-toggle-guide",
      until: `text('guide-text')==='Guide expanded'`
    },
    {
      name: "Open a dialog",
      work: "Mount the invitation form and both inputs",
      target: "#btn-open-dialog",
      until: `!!id('dialog-name') && !!id('dialog-email') && !!id('btn-cancel')`
    },
    {
      name: "Dismiss a dialog",
      work: "Remove the invitation form including its exit transition",
      target: "#btn-cancel",
      until: `!id('dialog-name') && !id('dialog-email') && !id('btn-cancel')`
    }
  ],
  dashboard: [
    {
      name: "Change reporting period",
      work: "Re-render a dashboard with 100 activity entries",
      target: "#metrics-month",
      until: `text('metrics-view')==='Monthly totals' && !!text('activity-99')`
    }
  ]
};
const ready: Record<App, string> = {
  showcase: `document.querySelector('.cart-actions output')?.textContent==='0 items in cart' && !!document.querySelector('.song-settings input') && !!document.querySelector('[aria-label="Play music"]')`,
  counter: `text('count-view')==='0' && text('tick-chip-39')==='Cell 39: Fresh'`,
  form: `text('form-summary').includes('size m - volume 50')`,
  list: `rows().length===60 && rows()[59].id==='row-59'`,
  shell: `text('panel-view')==='Overview panel' && !!text('backlog-view')`,
  dashboard: `!!text('activity-99') && text('metrics-view')==='Weekly totals' && document.querySelectorAll('#metrics-table tr').length===6`
};
// Timestamp the first mutation checkpoint at which the specified outcome holds.
// Capture events in the browser so automation and locator waits stay outside it.
function probe(app: App) {
  return `(() => {
    const id = key => document.getElementById(key);
    const text = key => id(key)?.textContent || '';
    const rows = () => Array.from(document.querySelectorAll('#data-list > [id^=row-]'));
    const tests = [() => ${app === "showcase" ? "" : `!!id('bench-ready') && `}(${ready[app]}),${steps[app].map((s) => `()=>(${s.until})`).join(",")}];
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

async function measure(page: Page, url: string, app: App) {
  const errors: string[] = [];
  page.setDefaultTimeout(5000);
  page.on("pageerror", (e) => errors.push(e.message));
  await page.addInitScript({ content: probe(app) });
  let step = "load";
  try {
    await page.goto(url);
    await page.waitForFunction("window.timings.length === 1");
    for (const [i, s] of steps[app].entries()) {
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

function batches() {
  return Array.from({ length: pairs }, () => ({ ms: [] as number[] }));
}

interface Stats {
  n: number;
  median: number;
  p95: number;
  min: number;
  max: number;
  mean: number;
  stdev: number;
}

// Median and p95 use the raw per-run milliseconds; p95 is the nearest-rank value.
function statistics(ms: number[]): Stats {
  const sorted = [...ms].sort((a, b) => a - b);
  const n = sorted.length;
  const median = n % 2 ? sorted[(n - 1) / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2;
  const p95 = sorted[Math.ceil(0.95 * n) - 1];
  const mean = sorted.reduce((a, b) => a + b, 0) / n;
  const stdev = Math.sqrt(sorted.reduce((a, b) => a + (b - mean) ** 2, 0) / n);
  return { n, median, p95, min: sorted[0], max: sorted[n - 1], mean, stdev };
}

async function run(tmp: string) {
  execFileSync(
    path.join(root, "node_modules/.bin/tsc"),
    ["-p", path.join(here, "tsconfig.ziran.json"), "--noEmit"],
    { cwd: root, stdio: "inherit" }
  );
  const bundles = apps.map((app) => build(app, tmp));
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
  const server = http.createServer((req, res) => {
    const url = new URL(req.url!, "http://localhost").pathname;
    const asset = assets.get(url);
    if (!asset) {
      res.writeHead(404).end();
      return;
    }
    res.writeHead(200, {
      "Content-Type": url.endsWith(".html")
        ? "text/html"
        : url.endsWith(".js")
          ? "text/javascript"
          : "application/octet-stream",
      "Cache-Control": "no-store"
    });
    res.end(asset);
  });
  await new Promise<void>((resolve, reject) =>
    server.once("error", reject).listen(0, "127.0.0.1", resolve)
  );
  try {
    const address = server.address();
    if (!address || typeof address === "string") {
      throw Error("Expected an HTTP port");
    }
    const browser = await chromium.launch({
      executablePath: process.env.CHROMIUM || "/usr/bin/chromium"
    });
    try {
      const workloads = apps.flatMap((app) =>
        [
          { name: `Load ${app}`, work: "Navigation start to the complete initial DOM" },
          ...steps[app]
        ].map(({ name, work }, i) => ({
          app,
          group: i ? app[0].toUpperCase() + app.slice(1) : "Startup",
          name,
          work,
          zx: batches(),
          mui: batches()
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
          react: version("react"),
          reactDOM: version("react-dom"),
          material: version("@mui/material"),
          emotion: version("@emotion/react"),
          esbuild: version("esbuild"),
          playwright: version("playwright-core"),
          node: process.version
        },
        compiler: {
          sha256: hash(fs.readFileSync(path.join(root, "build/ziran-compile"))),
          bytes: fs.statSync(path.join(root, "build/ziran-compile")).size
        },
        bundles,
        workloads
      };
      const order: Runtime[] = ["mui", "zx"];
      for (let p = 0; p < (smoke ? 1 : pairs); p++) {
        for (const app of apps) {
          const group = workloads.filter((w) => w.app === app);
          for (let i = 0; i < (smoke ? 1 : warmups + samples); i++) {
            for (const runtime of (p + i) % 2 ? [...order].reverse() : order) {
              const times = await measure(
                await browser.newPage({ viewport }),
                `http://127.0.0.1:${address.port}/${app}/${runtime}.html`,
                app
              );
              if (i >= warmups) {
                times.forEach((t, j) =>
                  group[j][runtime][p].ms.push(Number(t.toFixed(4)))
                );
              }
            }
          }
          console.log(
            `Pair ${p + 1} · ${app} · ${group.length} outcomes verified on both runtimes`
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
    server.close();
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
