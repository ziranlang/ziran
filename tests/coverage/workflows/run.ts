import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import type { Browser, Page } from "playwright-core";
import { buildCompiler } from "../compiler.ts";
import {
  launchBrowser,
  openWeb,
  root,
  settle,
  target,
  verifyReference
} from "../components/browser.ts";
import { apps, reference, ziran, type App } from "./apps.ts";
import { driver, type Journey, type Trace } from "./observe.ts";
import { accessibility } from "./accessibility.ts";
import { workflows } from "./journeys.ts";

const output = path.resolve(process.argv[2] ?? "/tmp/ziran-workflows.json");
assert(!output.startsWith(root + path.sep), "Write reports outside the checkout");
assert(
  process.env.ZIRAN_COVERAGE_XVFB === "1",
  "Run workflows with ZIRAN_COVERAGE_XVFB=1 inside tools/private-display"
);
const suites = [
  {
    name: "accessibility",
    title: "Accessibility",
    cases: accessibility,
    scope:
      "Chromium computed accessibility tree and keyboard focus at 390×844 and 1280×900 in the poll, Material gallery, controlled form and profile editor. Compares selected names, roles, states, descriptions and live regions to React DOM and Material UI. Names are case-sensitive. No screen reader, speech, contrast or WCAG assessment."
  },
  {
    name: "workflows",
    title: "Application workflows",
    cases: workflows,
    scope:
      "Production React DOM and Material UI versus compiled ZX web views. The poll, Material gallery, benchmark forms and shell, and a local profile editor run at 390×844 and 1280×900 in Chromium. In-memory interactions only. No network, persistence, native renderer, touch or pixel comparison."
  }
];
const digest = (bytes: Buffer | string) =>
  createHash("sha256").update(bytes).digest("hex");
const read = (file: string) => fs.readFileSync(path.join(root, file));

function capture(scratch: string) {
  const file = path.join(scratch, "inputs.json");
  execFileSync(
    "python3",
    ["scripts/site_coverage.py", "capture", "mui", "--output", file],
    { cwd: root }
  );
  const capture: { commit: string; inputs: { path: string; sha256: string }[] } =
    JSON.parse(fs.readFileSync(file, "utf8"));
  const files = new Set([
    "tests/coverage/react/inventory.json",
    "node_modules/react/cjs/react.production.js",
    "node_modules/@mui/material/index.mjs",
    "node_modules/react-dom/cjs/react-dom-client.production.js"
  ]);
  for (const name of fs.readdirSync(import.meta.dirname)) {
    if (/\.tsx?$/.test(name)) {
      files.add(`tests/coverage/workflows/${name}`);
    }
  }
  for (const app of Object.values(apps)) {
    files.add(app.file);
    if ("style" in app) {
      files.add(app.style);
    }
  }
  const inputs = new Map(capture.inputs.map((item) => [item.path, item.sha256]));
  for (const file of files) {
    inputs.set(file, digest(read(file)));
  }
  return {
    base: capture.commit,
    sources: Array.from(inputs, ([path, sha256]) => ({ path, sha256 }))
  };
}

function message(error: unknown, dir: string) {
  return String(error)
    .replaceAll(dir + "/", "")
    .replaceAll(root + "/", "")
    .replace(/\x1b\[[0-9;]*m/g, "")
    .trim()
    .slice(0, 600);
}

type Run = { trace: Trace; error?: string };

async function observe(
  browser: Browser,
  test: Journey,
  width: number,
  dir: string,
  open: (page: Page) => Promise<void>
): Promise<Run> {
  const page = await browser.newPage({
    viewport: { width, height: width === 390 ? 844 : 900 }
  });
  page.setDefaultTimeout(3500);
  const trace: Trace = [];
  const errors: string[] = [];
  page.on("pageerror", (error) => errors.push(error.message));
  try {
    await open(page);
    await page.locator("main > *").first().waitFor({ state: "attached" });
    await settle(page);
    await test.run(driver(page, trace));
    if (!trace.length) {
      throw Error("No checkpoints recorded");
    }
  } catch (error) {
    errors.push(message(error, dir));
  } finally {
    await page.close();
  }
  return { trace, error: errors.length ? errors.join(" ").slice(0, 700) : undefined };
}

function result(id: string, upstream: Run, zx: Run) {
  const invalid = upstream.trace.find((item) => item.expected !== item.observed);
  const mismatch = upstream.trace.findIndex(
    (item, i) =>
      item.observed !== zx.trace[i]?.observed || item.label !== zx.trace[i]?.label
  );
  const status =
    upstream.error || invalid
      ? "unresolved"
      : zx.error || mismatch !== -1 || upstream.trace.length !== zx.trace.length
        ? "fail"
        : "pass";
  let detail: string;
  if (upstream.error) {
    detail = `Reference could not complete after ${upstream.trace.length} checkpoints. ${upstream.error}`;
  } else if (invalid) {
    detail = `Reference at ${invalid.label} returned ${JSON.stringify(invalid.observed)}, expected ${JSON.stringify(invalid.expected)}.`;
  } else if (mismatch !== -1 && zx.trace[mismatch]) {
    const expected = upstream.trace[mismatch];
    detail = `${expected.label} differed. Reference ${JSON.stringify(expected.observed)}, ZX ${JSON.stringify(zx.trace[mismatch].observed)}.`;
  } else if (zx.error) {
    detail = `ZX stopped after ${zx.trace.length} checkpoints, reference completed ${upstream.trace.length}. ${zx.error}`;
  } else if (status === "fail") {
    detail = `Reference completed ${upstream.trace.length} checkpoints and ZX completed ${zx.trace.length}.`;
  } else {
    detail =
      "Both reported " +
      upstream.trace
        .map(({ label, observed }) => `${label} ${JSON.stringify(observed)}`)
        .join(", ") +
      ".";
  }
  return {
    id,
    status,
    detail,
    backends: { browser: status },
    reference: upstream,
    ziran: zx
  };
}

// Compile every pair before starting any journey. Once the inputs have been
// verified, the browser needs only the in-memory reference and private files.
function prepare(scratch: string, app: App) {
  const dir = path.join(scratch, app);
  fs.mkdirSync(dir);
  const { html, script } = reference(app);
  const open = async (page: Page) => {
    await page.route(target + "**", (route) =>
      route.request().url() === target
        ? route.fulfill({ contentType: "text/html", body: html })
        : route.request().url() === target + "reference.js"
          ? route.fulfill({ contentType: "text/javascript", body: script })
          : route.fulfill({ status: 404 })
    );
    await page.goto(target);
  };
  let rejection: string | undefined;
  try {
    ziran(app, dir);
  } catch (error) {
    if (typeof (error as { status?: number }).status !== "number") {
      throw error;
    }
    rejection = message(error, dir);
  }
  return { app, dir, html, script, open, rejection };
}

type Prepared = ReturnType<typeof prepare>;

function fingerprint({ app, dir, html, script }: Prepared) {
  return {
    app,
    reference: { html: digest(html), script: digest(script) },
    ziran: fs
      .readdirSync(dir)
      .filter((file) => file.startsWith("view"))
      .map((file) => ({
        file,
        sha256: digest(fs.readFileSync(path.join(dir, file)))
      }))
  };
}

async function measure(browser: Browser, programs: Prepared[]) {
  const results = new Map(
    suites.map((suite) => [suite.name, [] as ReturnType<typeof result>[]])
  );
  for (const { app, dir, open, rejection } of programs) {
    for (const suite of suites) {
      for (const test of suite.cases.filter((test) => test.app === app)) {
        for (const width of [1280, 390]) {
          const upstream = await observe(browser, test, width, dir, open);
          const zx = rejection
            ? { trace: [], error: rejection }
            : await observe(browser, test, width, dir, (page) => openWeb(page, dir));
          const item = result(`${test.id}-${width}`, upstream, zx);
          results.get(suite.name)!.push(item);
          console.log(
            item.status,
            item.id,
            item.status === "pass" ? "" : item.detail.slice(0, 300)
          );
        }
      }
    }
  }
  const ids = new Set<string>();
  return {
    suites: suites.map(({ cases, ...suite }) => {
      const rows = results.get(suite.name)!;
      assert.equal(rows.length, cases.length * 2);
      for (const row of rows) {
        assert(!ids.has(row.id));
        ids.add(row.id);
      }
      return { ...suite, results: rows };
    })
  };
}

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-workflows-"));
try {
  const inputs = capture(scratch);
  for (const name of ["react", "mui"]) {
    verifyReference(
      JSON.parse(read(`tests/coverage/${name}/inventory.json`).toString())
    );
  }
  buildCompiler();
  const compiler = digest(read("build/ziran-compile"));
  const programs = (Object.keys(apps) as App[]).map((app) => prepare(scratch, app));
  const artifacts = programs.map(fingerprint);
  const after = capture(scratch);
  assert.deepEqual(after.sources, inputs.sources, "Sources changed during compilation");
  assert.equal(
    digest(read("build/ziran-compile")),
    compiler,
    "Compiler changed during compilation"
  );
  const browser = await launchBrowser(process.env);
  try {
    const measurement = await measure(browser, programs);
    assert.deepEqual(
      programs.map(fingerprint),
      artifacts,
      "Browser artifacts changed during measurement"
    );
    const report = {
      measured: new Date().toISOString(),
      ...inputs,
      browser: browser.version(),
      compiler,
      artifacts,
      ...measurement
    };
    fs.writeFileSync(output, JSON.stringify(report, null, 2) + "\n");
    console.log(output);
  } finally {
    await browser.close();
  }
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
