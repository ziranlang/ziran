import { strict as assert } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { buildSync } from "esbuild";
import {
  compileWeb,
  launchBrowser,
  openWeb,
  root,
  runNative,
  serveAssets,
  settle,
  verifyReference
} from "./browser.ts";
import type { Browser, Page } from "playwright-core";
import { buildCompiler } from "../compiler.ts";
import { freezeUICompiler } from "../freeze.ts";
import { cases as react } from "../react/cases.ts";
import { cases as mui } from "../mui/cases.ts";
import { chartBatches, chartViews, prepareViews, readCharts } from "./x-charts.ts";
import { cases as charts } from "../x-charts/cases.ts";

type Step =
  | string
  | { fill: string; value: string }
  | { press: string; key: string }
  | { key: string }
  | { hover: string }
  | { at: [number, number] }
  // Chart brushes must be observed before release clears their selection.
  | { move: [number, number] }
  | { down: boolean };

export type Probe = {
  id: string;
  feature: string;
  imports?: string[];
  materialImports?: string[];
  source: string;
  /** The body of an async function whose text result is compared. */
  run?: string;
  /** Names that `run` imports from other React entry points. */
  entries?: Record<string, string[]>;
  /** Run the reference in Node, where React ships its complete server API. */
  node?: boolean;
  /** Compare with React's development build; some APIs exist only there. */
  development?: boolean;
  child?: string;
  steps?: Step[];
  selector?: string;
  ready?: string[];
  detached?: string[];
  read?: (node: HTMLElement) => string;
  /** Empty for whatever the original gives, which has to be something. */
  expected: string[];
};

const modules = path.join(root, "modules");

// The library a suite compares: our entry, the npm package and the cases.
type Library = { entry: string; package: string; cases: Probe[] };
const libraries: Record<string, Library | undefined> = {
  mui: { entry: "mui/material", package: "@mui/material", cases: mui },
  "x-charts": { entry: "charts/x-charts", package: "@mui/x-charts", cases: charts }
};

// Import the API under test first, before helpers that a compound view needs.
function dependencies(probe: Probe, material: boolean) {
  // Features of a chart are its properties, such as BarChart.grid.
  // An entry probe names its APIs itself. A member such as Children.map needs
  // its owner, and names from other packages come from their own entry points.
  const feature = probe.feature.split(".")[0];
  const own =
    !probe.run || (!probe.feature.includes("/") && !/^react-dom/.test(feature));
  const listed = Object.values(probe.entries ?? {}).flat();
  const hooks = material || !own || listed.includes(feature) ? [] : [feature];
  // These X Charts groups inventory prop types exercised through the chart
  // in materialImports. They do not name runtime imports for these cases.
  const chartProps =
    probe.id.startsWith("x-charts-") &&
    ["XAxis", "YAxis", "ChartsLegend", "ChartsTooltip"].includes(probe.feature);
  const widgets =
    material && !chartProps && !probe.feature.includes(".") ? [probe.feature] : [];
  return {
    hooks: [...new Set([...hooks, ...(probe.imports ?? [])])],
    widgets: [...new Set([...widgets, ...(probe.materialImports ?? [])])]
  };
}

// The document library of each entry point in the ziran/react package.
const entrySource: Record<string, string> = {
  react: "react",
  "react/jsx-runtime": "react/jsx-runtime.c",
  "react/jsx-dev-runtime": "react/jsx-dev-runtime.c",
  "react/compiler-runtime": "react/compiler-runtime.c",
  "react-dom": "react/dom.c",
  "react-dom/client": "react/client.c",
  "react-dom/server": "react/server.c",
  "react-dom/static": "react/static.c",
  "react-dom/test-utils": "react/test-utils.c"
};

const helpers = `const tick = () => new Promise((done: any) => setTimeout(done, 60));
  const chars = (part: any): string => {
    if (typeof part === "string") return part;
    let text = "";
    for (let i = 0; i < part.length; i++) text += String.fromCharCode(part[i]);
    return text;
  };`;

function entryProgram(probe: Probe, dir: string) {
  const { hooks } = dependencies(probe, false);
  const from = (names: string[], entry: string) =>
    `import { ${names.join(", ")} } from ${JSON.stringify(
      path.relative(dir, path.join(modules, entry))
    )};`;
  return `import { print } from "ziran";
    ${from([...hooks, "component"], "react")}
    ${Object.entries(probe.entries ?? {})
      .map(([entry, names]) => from(names, entrySource[entry]))
      .join("\n")}
    ${helpers}
    const sink = (write: any, end: any): any => ({
      write(part: any) { write(part); return true; }, end });
    async function run(): Promise<any> { ${probe.run} }
    export async function main() {
      try {
        print(String(await run()));
      } catch (error: any) {
        print("failed: " + String(error?.message ?? error));
      }
    }`;
}

function program(probe: Probe, library: Library | undefined, dir: string) {
  if (probe.run) {
    return entryProgram(probe, dir);
  }
  const { hooks, widgets } = dependencies(probe, Boolean(library));
  hooks.push("createRoot");
  if (probe.child) {
    hooks.push("component");
  }
  function from(names: string[], entry: string) {
    const relative = path.relative(dir, path.join(modules, entry));
    return `import { ${names.join(", ")} } from ${JSON.stringify(relative)};`;
  }
  return `${library ? from(widgets, library.entry) : ""}
    ${from(hooks, "react")}
    ${probe.child ? `const Row = component(${probe.child});` : ""}
    ${probe.source}
    const render = createRoot(App);
    export default (
      <window title="probe" w={1280} h={720} bg="#ffffff">
        <main className="mui">{render()}</main>
      </window>
    );`;
}

// Compile the library once. Each fresh document initializes only its own view,
// so child component identities and styled widgets survive subsequent renders.
function viewProgram(views: Probe[], library: Library, dir: string) {
  const definitions = views.map(
    (view, i) => `function View${i}() {
    ${view.child ? `const Row = component(${view.child});` : ""}
    ${view.source}
    return App;
  }`
  );
  const choices = views.map(
    (view, i) => `if (selected === ${JSON.stringify(view.id)}) return View${i}();`
  );
  const imports = views.flatMap((view) => view.imports ?? []);
  if (views.some((view) => view.child)) {
    imports.push("component");
  }
  return program(
    {
      ...views[0],
      child: undefined,
      imports,
      materialImports: views.flatMap((view) => dependencies(view, true).widgets),
      source: `import { readData } from "ziran";
      const selected: string = readData("coverage", "view", "");
      ${definitions.join("\n")}
      function chooseView() {
        ${choices.join("\n")}
        throw new Error("Unknown view: " + selected);
      }
      const App = chooseView();`
    },
    library,
    dir
  );
}

// Bundle the pinned libraries once. Only the selected case is initialized in
// each fresh document, including any module-scope counters, refs and promises.
function entryReference(probe: Probe, node: boolean) {
  const { hooks } = dependencies(probe, false);
  const take = (names: string[], from: string) =>
    names.length ? `const { ${names.join(", ")} } = ${from};` : "";
  const entries = Object.entries(probe.entries ?? {})
    .map(([entry, names]) => take(names, `entries[${JSON.stringify(entry)}]`))
    .join("\n");
  return `${JSON.stringify(probe.id)}: async () => {
    ${take(hooks, "React")}
    ${entries}
    ${helpers}
    const component = (render: any) => render;
    const sink = ${node ? "nodeSink" : "undefined"};
    const run = async () => { ${probe.run} };
    return String(await run());
  }`;
}

function entryBundle(probes: Probe[], node: boolean, development: boolean) {
  const load = [
    "react",
    "react/jsx-runtime",
    "react/jsx-dev-runtime",
    "react/compiler-runtime",
    "react-dom",
    "react-dom/client",
    "react-dom/server",
    "react-dom/test-utils",
    ...(node ? ["react-dom/static"] : [])
  ];
  const source = (entry: string) =>
    entry === "react-dom/server" && !node ? "react-dom/server.browser" : entry;
  const bundle = buildSync({
    stdin: {
      contents: `${load
        .map(
          (entry, i) => `import * as entry${i} from ${JSON.stringify(source(entry))};`
        )
        .join("\n")}
      ${
        node
          ? `import { Writable } from "node:stream";
        const nodeSink = (write: any, end: any) => new Writable({
          write(part, _encoding, next) { write(part); next(); },
          final(next) { next(); end(); }
        });`
          : ""
      }
      const React: any = entry0;
      const entries: any = {${load.map((entry, i) => `${JSON.stringify(entry)}: entry${i}`).join()}};
      globalThis.IS_REACT_ACT_ENVIRONMENT = ${development};
      const cases = {${probes.map((probe) => entryReference(probe, node)).join(",\n")}};
      ${
        node
          ? "const result = {}; for (const id in cases) result[id] = await cases[id](); console.log(JSON.stringify(result));"
          : `const probe = document.createElement("p");
        probe.id = "probe";
        document.body.prepend(probe);
        cases[new URLSearchParams(location.search).get("case")]().then((text) => {
          probe.textContent = text;
          probe.className = "done";
        });`
      }`,
      loader: "tsx",
      resolveDir: root
    },
    define: {
      "process.env.NODE_ENV": JSON.stringify(development ? "development" : "production")
    },
    bundle: true,
    format: node ? "esm" : "iife",
    platform: node ? "node" : "browser",
    banner: node
      ? {
          js: 'import { createRequire } from "node:module"; const require = createRequire("/");'
        }
      : undefined,
    logLevel: "error",
    write: false
  });
  return Buffer.from(bundle.outputFiles[0].contents);
}

function nodeReferences(probes: Probe[]) {
  if (!probes.length) {
    return {};
  }
  const output = execFileSync(process.execPath, ["--input-type=module", "-"], {
    input: entryBundle(probes, true, false),
    encoding: "utf8",
    timeout: 60000
  });
  return JSON.parse(output) as Record<string, string>;
}

function referenceBundle(probes: Probe[], library?: Library) {
  const cases = probes.map((probe) => {
    const { hooks, widgets } = dependencies(probe, Boolean(library));
    return `${JSON.stringify(probe.id)}: () => {
      const { ${hooks.join(", ")} } = React;
      ${library ? `const { ${widgets.join(", ")} } = Library;` : ""}
      ${probe.child ? `const Row = ${probe.child};` : ""}
      ${probe.source}
      const root = createRoot(document.getElementById("root"));
      flushSync(() => root.render(<App />));
    }`;
  });
  const bundle = buildSync({
    stdin: {
      contents: `import * as React from "react";
      import { createRoot } from "react-dom/client";
      import { flushSync } from "react-dom";
      ${library ? `import * as Library from ${JSON.stringify(library.package)};` : ""}
      const cases = {${cases.join(",\n")}};
      cases[new URLSearchParams(location.search).get("case")]();`,
      loader: "tsx",
      resolveDir: root
    },
    define: { "process.env.NODE_ENV": '"production"' },
    bundle: true,
    write: false
  });
  return bundle.outputFiles[0].contents;
}

async function observe(page: Page, probe: Probe, trace: string[] = []) {
  for (const step of [null, ...(probe.steps ?? [])]) {
    if (typeof step === "string") {
      await page.locator(step).click();
    } else if (step && "fill" in step) {
      await page.locator(step.fill).fill(step.value);
    } else if (step && "press" in step) {
      await page.locator(step.press).press(step.key);
    } else if (step && "key" in step) {
      await page.keyboard.press(step.key);
    } else if (step && "hover" in step) {
      await page.locator(step.hover).hover();
    } else if (step && "at" in step) {
      await page.mouse.click(...step.at);
    } else if (step && "move" in step) {
      await page.mouse.move(...step.move, { steps: 5 });
    } else if (step && "down" in step) {
      if (step.down) {
        await page.mouse.down();
      } else {
        await page.mouse.up();
      }
    }
    const ready = probe.ready?.[trace.length];
    if (ready) {
      await page.locator(ready).waitFor({ state: "attached" });
    }
    const detached = probe.detached?.[trace.length];
    if (detached) {
      await page.locator(detached).waitFor({ state: "detached" });
    }
    await settle(page);
    const node = page.locator(probe.selector ?? "#probe");
    trace.push(
      probe.read ? await node.evaluate(probe.read) : (await node.textContent())!.trim()
    );
  }
  return trace;
}

export async function references(
  browser: Browser,
  probes: Probe[],
  library?: Library,
  batches: Probe[][] = []
) {
  const { singles, views } = chartViews(probes, batches);
  const pages = new Map(batches.map((batch) => [batch[0], batch]));
  const entry = (development: boolean) =>
    probes.filter((p) => p.run && !p.node && Boolean(p.development) === development);
  const bundles: Record<string, Buffer> = {
    view: Buffer.from(referenceBundle(views, library)),
    ...(library
      ? {}
      : {
          entry: entryBundle(entry(false), false, false),
          development: entryBundle(entry(true), false, true)
        })
  };
  const kind = (probe: Probe) =>
    !probe.run ? "view" : probe.development ? "development" : "entry";
  const files = new Map<string, Buffer>();
  for (const [name, bundle] of Object.entries(bundles)) {
    files.set(`${name}.js`, bundle);
    files.set(
      `${name}.html`,
      Buffer.from(
        `<!doctype html><div id="root"></div><script src="/${name}.js"></script>`
      )
    );
  }
  const onServer = nodeReferences(probes.filter((probe) => probe.node));
  const page = await browser.newPage();
  page.setDefaultTimeout(5000);
  page.setDefaultNavigationTimeout(45000);
  const errors: string[] = [];
  page.on("pageerror", (error) => errors.push(error.message));
  const assets = await serveAssets(files);
  page.once("close", assets.close);
  const observations = new Map<string, string[]>();
  const failures: string[] = [];
  function record(probe: Probe, expected: string[]) {
    if (probe.expected.length) {
      assert.deepEqual(expected, probe.expected, probe.id);
    } else {
      assert.ok(expected.every(Boolean), `${probe.id}: The original shows nothing`);
    }
    observations.set(probe.id, expected);
  }
  for (const probe of [...singles, ...pages.keys()]) {
    errors.length = 0;
    try {
      if (probe.node) {
        assert.deepEqual([onServer[probe.id]], probe.expected);
        observations.set(probe.id, probe.expected);
        continue;
      }
      await page.goto(
        `${assets.url}${kind(probe)}.html?case=${encodeURIComponent(probe.id)}`
      );
      assert.deepEqual(errors, []);
      const batch = pages.get(probe);
      if (batch) {
        const values = await readCharts(page, batch);
        batch.forEach((item, i) => record(item, [values[i]]));
      } else {
        record(probe, await observe(page, probe));
      }
      assert.deepEqual(errors, []);
    } catch (error) {
      failures.push(`${probe.id}: ${errors.join(" ")} ${String(error).slice(0, 500)}`);
    }
  }
  await page.close();
  if (failures.length) {
    throw Error(`Invalid reference behavior:\n${failures.join("\n")}`);
  }
  return observations;
}

export async function components(
  reference: {
    suite: string;
    sources: { name: string; sha256: string; version: string }[];
  },
  scratch: string,
  env: NodeJS.ProcessEnv,
  /** Compare only these cases while working on one feature. */
  only?: RegExp
) {
  const library = libraries[reference.suite];
  verifyReference(reference);
  const frozen =
    reference.suite === "x-charts" || reference.suite === "mui"
      ? freezeUICompiler(reference.suite, root, scratch, env)
      : undefined;
  if (!frozen) {
    buildCompiler();
  }
  const browser = await launchBrowser(env);
  const results = [];
  try {
    const probes = (library?.cases ?? react).filter(({ id }) => !only || only.test(id));
    const batches = reference.suite === "x-charts" ? chartBatches(probes) : [];
    const observations = await references(browser, probes, library, batches);
    const viewRun =
      library && probes.length > 1 && probes.every((p) => !p.run)
        ? await prepareViews(
            browser,
            probes,
            batches,
            scratch,
            env,
            frozen?.compiler,
            (views, dir) => viewProgram(views, library, dir)
          )
        : undefined;
    async function compare(probe: Probe) {
      const { id, feature } = probe;
      const expected = observations.get(id)!;
      const dir = viewRun?.dir ?? fs.mkdtempSync(path.join(scratch, `${id}-`));
      const input = path.join(dir, "probe.tsx");
      if (!viewRun) {
        fs.writeFileSync(input, program(probe, library, dir));
      }
      const errors: string[] = [];
      const actual: string[] = [];
      let page: Page | undefined;
      try {
        // The native runner owns a complete document; a window page has none.
        if (probe.run) {
          actual.push(runNative(input, env));
          assert.deepEqual(actual, expected);
          return {
            id,
            feature,
            expected,
            actual,
            status: "pass" as const,
            backends: { compile: "pass", native: "pass" }
          };
        }
        const drawing = viewRun?.drawings.get(id);
        if (drawing) {
          actual.push(...drawing);
        } else {
          if (!viewRun) {
            compileWeb(input, dir, env, frozen?.compiler);
          }
          page = await browser.newPage();
          page.setDefaultTimeout(5000);
          page.on("pageerror", (e) => errors.push(e.message));
          if (viewRun) {
            await viewRun.open(page, id);
          } else {
            await openWeb(page, dir);
          }
          await observe(page, probe, actual);
        }
        assert.deepEqual(errors, []);
        assert.deepEqual(actual, expected);
        return {
          id,
          feature,
          expected,
          actual,
          status: "pass" as const,
          backends: { compile: "pass", browser: "pass" }
        };
      } catch (error) {
        // Infrastructure failures cannot establish behavior for an API.
        if (
          !page &&
          !actual.length &&
          typeof (error as { status?: number }).status !== "number"
        ) {
          throw error;
        }
        const detail = [...errors, String(error)]
          .join("\n")
          .replaceAll(dir + "/", "")
          .replaceAll(root + "/", "")
          .trim()
          .slice(0, 800);
        return {
          id,
          feature,
          expected,
          actual,
          status: "fail" as const,
          backends:
            page || viewRun?.drawings.has(id)
              ? { compile: "pass", browser: "fail" }
              : actual.length
                ? { compile: "pass", native: "fail" }
                : { compile: "fail" },
          detail
        };
      } finally {
        await page?.close();
      }
    }
    // Each MUI view gets a fresh browser context. Only the immutable build is
    // shared. Keep inventory order for the frozen reference digest.
    const width = reference.suite === "mui" && viewRun ? 3 : 1;
    for (let i = 0; i < probes.length; i += width) {
      results.push(...(await Promise.all(probes.slice(i, i + width).map(compare))));
    }
  } finally {
    await browser.close();
  }
  if (frozen) {
    try {
      const measurement = frozen.finish(
        results.map((row) => JSON.stringify([row.id, row.expected]))
      );
      return Object.assign(results, { measurement });
    } catch (error) {
      const failed = results.filter((row) => row.status === "fail");
      console.error(
        `${reference.suite}: uncertified comparison, ${failed.length} failures in ${results.length} cases`
      );
      for (const row of failed) {
        console.error(`${row.id}: ${row.detail}`);
      }
      throw error;
    }
  }
  return results;
}
