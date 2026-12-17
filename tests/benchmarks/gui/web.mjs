/* Web leg of the GUI benchmarks: the app's web build in headless Chromium.

Called by run.py per app:

  node web.mjs <build-dir> '<app json>' --visits 10 --log <path>

Prints one aggregate JSON object on stdout. Each visit uses a fresh browser
context and an uncached load from a route-served origin. A document-start
script records every requestAnimationFrame timestamp and the arrival time of
real pointer, keyboard and wheel events; input-to-frame latency is the first
frame timestamp after each event arrived. The rAF cadence is the browser's
frame production, not a physical display.
*/

import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium } from "playwright-core";

function median(values) {
  if (!values.length) return null;
  const ordered = [...values].sort((a, b) => a - b);
  return ordered[Math.floor(ordered.length / 2)];
}

function percentile(values, fraction) {
  if (!values.length) return null;
  const ordered = [...values].sort((a, b) => a - b);
  const index = Math.min(ordered.length - 1, Math.round(fraction * (ordered.length - 1)));
  return ordered[index];
}

const INIT = `
  window.__gui = { frames: [], events: [] };
  const push = (t) => {
    if (window.__gui.frames.length < 20000) window.__gui.frames.push(t);
  };
  const pump = () => { push(performance.now()); requestAnimationFrame(pump); };
  requestAnimationFrame(pump);
  const record = (name) => (event) => {
    if (window.__gui.events.length < 20000) {
      window.__gui.events.push({ type: name, t: performance.now() });
    }
  };
  addEventListener("pointerdown", record("click"), true);
  addEventListener("keydown", record("typing"), true);
  addEventListener("wheel", record("scroll"), true);
`;

function parseArgs(argv) {
  const args = { dir: argv[0], app: JSON.parse(argv[1]), visits: 10, log: "" };
  for (let i = 2; i < argv.length; i += 1) {
    if (argv[i] === "--visits") args.visits = Number(argv[i + 1]);
    if (argv[i] === "--log") args.log = argv[i + 1];
  }
  return args;
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function stepsFor(app) {
  const { w, h } = app.window;
  const cx = Math.floor(w / 2);
  const cy = Math.floor(h / 2);
  switch (app.script) {
    case "counter":
      return Array.from({ length: 8 }, () => [{ op: "click", x: 36, y: 60 }, { op: "sleep", ms: 300 }]).flat();
    case "forms":
      return [
        { op: "click", x: 111, y: 26 },
        { op: "sleep", ms: 400 },
        { op: "click", x: 620, y: 376 },
        { op: "sleep", ms: 300 },
        { op: "type", text: "gui", delay: 120 },
        { op: "key", name: "Tab" },
        { op: "sleep", ms: 300 },
        { op: "type", text: "benchmark", delay: 120 },
        { op: "sleep", ms: 600 },
      ];
    case "diary":
      return [
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "click", x: cx, y: cy },
        { op: "sleep", ms: 400 },
        { op: "type", text: "gui benchmark", delay: 100 },
        { op: "sleep", ms: 600 },
      ];
    case "practice": {
      const steps = [];
      for (let i = 0; i < 4; i += 1) {
        steps.push({ op: "wheel", dy: 400 }, { op: "sleep", ms: 350 });
      }
      for (let y = 280; y < Math.min(h - 60, 620); y += 60) {
        steps.push({ op: "click", x: cx, y }, { op: "sleep", ms: 800 });
      }
      steps.push({ op: "sleep", ms: 4000 });
      return steps;
    }
    case "breeze":
      return [
        { op: "sleep", ms: 2000 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
        { op: "wheel", dy: 400 }, { op: "sleep", ms: 350 },
      ];
    default:
      return [];
  }
}

async function treeCpuRss(marker) {
  /* Sum CPU jiffies and peak RSS over every process whose command line
     carries the marker string (the visit's unique Chromium profile dir),
     reading /proc directly so a visit's CPU is a true jiffy delta. */
  const { execFileSync } = await import("node:child_process");
  let out;
  try {
    out = execFileSync("ps", ["-eo", "pid,args", "--no-headers"], { encoding: "utf8" });
  } catch {
    return { pids: [], cpuJiffies: 0, rssKib: 0 };
  }
  const pids = out
    .split("\n")
    .filter((line) => line.includes(marker))
    .map((line) => Number(line.trim().split(/\s+/)[0]))
    .filter((pid) => Number.isInteger(pid) && pid > 0);
  const clock = 100;
  let cpuJiffies = 0;
  let rssKib = 0;
  const pageSize = 4096;
  for (const pid of pids) {
    try {
      const stat = fs.readFileSync(`/proc/${pid}/stat`, "utf8");
      const fields = stat.slice(stat.lastIndexOf(")") + 2).split(" ");
      cpuJiffies += Number(fields[11]) + Number(fields[12]);
      const rssPages = Number(fs.readFileSync(`/proc/${pid}/statm`, "utf8").split(" ")[1]);
      rssKib = Math.max(rssKib, (rssPages * pageSize) / 1024);
    } catch {
      /* the process may exit between listing and reading */
    }
  }
  return { pids, cpuJiffies, rssKib };
}

async function runSteps(page, steps) {
  const latencies = [];
  const readState = () =>
    page.evaluate(() => ({
      frames: window.__gui.frames.slice(),
      events: window.__gui.events.slice(),
    }));
  const before = await readState();
  let state = before;
  const eventAfter = (snapshot, t, type) => {
    const found = snapshot.events.find((event) => event.t > t && (type === undefined || event.type === type));
    return found;
  };
  for (const step of steps) {
    const t0 = (await readState()).events.at(-1)?.t ?? 0;
    if (step.op === "click") await page.mouse.click(step.x, step.y);
    else if (step.op === "type") await page.keyboard.type(step.text, { delay: step.delay ?? 110 });
    else if (step.op === "key") await page.keyboard.press(step.name);
    else if (step.op === "wheel") {
      await page.mouse.move(Math.floor(page.viewportSize().width / 2), Math.floor(page.viewportSize().height / 2));
      await page.mouse.wheel(0, step.dy);
    } else if (step.op === "sleep") {
      await sleep(step.ms);
      continue;
    }
    const after = await readState();
    const kind = step.op === "click" ? "click" : step.op === "type" || step.op === "key" ? "typing" : step.op === "wheel" ? "scroll" : null;
    if (kind) {
      const types = kind === "typing" ? ["typing"] : kind === "click" ? ["click"] : ["scroll"];
      const event = after.events.find((e) => e.t > t0 && types.includes(e.type));
      const frame = event ? after.frames.find((f) => f > event.t) : undefined;
      if (event && frame !== undefined) latencies.push({ kind, latency: frame - event.t });
    }
    state = after;
  }
  return { latencies, state, framesInSteps: state.frames.length - before.frames.length };
}

function guessType(name) {
  if (name.endsWith(".html")) return "text/html";
  if (name.endsWith(".js") || name.endsWith(".mjs")) return "text/javascript";
  if (name.endsWith(".zx")) return "application/octet-stream";
  if (name.endsWith(".css")) return "text/css";
  if (name.endsWith(".png")) return "image/png";
  return "application/octet-stream";
}

await (async () => {
  const args = parseArgs(process.argv.slice(2));
  const steps = stepsFor(args.app);
  const executablePath = process.env.CHROMIUM || "/usr/bin/chromium";
  const visits = [];
  try {
    const total = args.visits + 2; // two warmup visits
    for (let visit = 0; visit < total; visit += 1) {
      /* A fresh persistent context per visit gives the process tree a
         unique --user-data-dir to match /proc rows against. */
      const profileDir = fs.mkdtempSync(path.join(os.tmpdir(), "gui-bench-chrome-"));
      const context = await chromium.launchPersistentContext(profileDir, {
        executablePath,
        headless: true,
        viewport: { width: args.app.window.w, height: args.app.window.h },
      });
      const page = context.pages()[0] ?? (await context.newPage());
      await page.addInitScript(INIT);
      const errors = [];
      page.on("pageerror", (error) => errors.push(error.message));
      await page.route("**/*", (route) => {
        const url = new URL(route.request().url());
        const name = url.pathname === "/" ? (args.app.web_entry ?? `${args.app.id}.html`)
          : url.pathname.slice(1);
        const file = path.join(args.dir, path.basename(name));
        if (!fs.existsSync(file)) return route.abort();
        return route.fulfill({ path: file, contentType: guessType(name) });
      });
      await page.goto("http://gui.bench/", { waitUntil: "load", timeout: 60000 });
      const paints = await page.evaluate(() => {
        const fcp = performance
          .getEntriesByType("paint")
          .find((entry) => entry.name === "first-contentful-paint");
        return { fcp: fcp ? fcp.startTime : null, first: window.__gui.frames[0] ?? null };
      });
      const measured = visit >= 2;
      const cpuBefore = measured ? await treeCpuRss(profileDir) : null;
      const { latencies, state, framesInSteps } = await runSteps(page, steps);
      const cpuAfter = measured ? await treeCpuRss(profileDir) : null;
      const intervals = [];
      const frames = state.frames;
      for (let i = 1; i < frames.length; i += 1) intervals.push(frames[i] - frames[i - 1]);
      visits.push({
        measured,
        fcp_ms: paints.fcp,
        first_frame_ms: paints.first,
        frame_intervals_ms: intervals.slice(0, 4000),
        latencies,
        cpu_jiffies: measured ? cpuAfter.cpuJiffies - cpuBefore.cpuJiffies : null,
        frames_in_steps: framesInSteps,
        rss_kib: cpuAfter ? cpuAfter.rssKib : null,
        errors,
      });
      await context.close();
      fs.rmSync(profileDir, { recursive: true, force: true });
    }
  } finally {
    /* persistent contexts each own a browser process; nothing to close here */
  }

  const measuredVisits = visits.filter((visit) => visit.measured && !visit.errors.length);
  const intervals = measuredVisits.flatMap((visit) => visit.frame_intervals_ms);
  const latenciesOf = (kind) =>
    measuredVisits.flatMap((visit) => visit.latencies.filter((step) => step.kind === kind).map((step) => step.latency));
  const fcp = measuredVisits.map((visit) => visit.fcp_ms).filter((value) => value !== null);
  const jiffiesOf = measuredVisits.map((visit) => visit.cpu_jiffies).filter((value) => value !== null);
  const framesInSteps = measuredVisits.map((visit) => visit.frames_in_steps).filter((value) => value > 0);
  const medianJiffies = median(jiffiesOf);
  const aggregate = {
    app: args.app.id,
    visits: measuredVisits.length,
    cold_start_fcp_ms: { samples: fcp, median: median(fcp) },
    cold_start_first_frame_ms: {
      median: median(measuredVisits.map((visit) => visit.first_frame_ms).filter((value) => value !== null)),
    },
    frames: {
      count: intervals.length,
      p50_ms: percentile(intervals, 0.5),
      p90_ms: percentile(intervals, 0.9),
      p99_ms: percentile(intervals, 0.99),
    },
    click_latency_ms: median(latenciesOf("click")),
    typing_latency_ms: median(latenciesOf("typing")),
    scroll_latency_ms: median(latenciesOf("scroll")),
    cpu_jiffies_per_visit: { samples: jiffiesOf, median: medianJiffies },
    /* one jiffy = 10 ms at the usual 100 Hz kernel clock */
    cpu_ms_per_frame: framesInSteps.length && medianJiffies !== null
      ? (medianJiffies * 10) / median(framesInSteps)
      : null,
    peak_rss_kib: Math.max(0, ...measuredVisits.map((visit) => visit.rss_kib ?? 0)),
    failed_visits: visits.filter((visit) => visit.errors.length).length,
    errors: visits.flatMap((visit) => visit.errors).slice(0, 10),
  };
  process.stdout.write(JSON.stringify(aggregate));
  if (args.log) fs.writeFileSync(args.log, JSON.stringify(visits));
})().catch((error) => {
  console.error(String(error && error.stack ? error.stack : error));
  process.exit(1);
});
