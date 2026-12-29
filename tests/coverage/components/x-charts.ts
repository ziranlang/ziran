import fs from "node:fs";
import path from "node:path";
import type { Browser, Page } from "playwright-core";
import { compileWeb, serveAssets, settle } from "./browser.ts";
import type { Probe } from "./run.ts";

// Fixed-size, read-only charts can share one layout. Interactions, document-wide
// queries and responsive charts each need their own page.
export function chartBatches(probes: Probe[]) {
  const charts = probes.filter(
    (p) =>
      p.read &&
      !p.steps &&
      !p.ready &&
      !p.detached &&
      !p.selector &&
      !p.run &&
      !p.child &&
      !p.imports &&
      !/document\.|window\./.test(String(p.read)) &&
      /^function App\(\) \{ return <div id="probe"><\w+ width=\{\d+\} height=\{\d+\}/.test(
        p.source
      )
  );
  const batches: Probe[][] = [];
  for (let start = 0; start < charts.length; start += 24) {
    const batch = charts.slice(start, start + 24);
    if (batch.length < 2) {
      break;
    }
    batches.push(batch);
  }
  return batches;
}

function chartPage(batch: Probe[]): Probe {
  const definitions = batch.map((p, i) =>
    p.source
      .replace("function App()", `function Chart${i}()`)
      .replace('id="probe"', `id="probe${i}"`)
  );
  const source = `${definitions.join("\n")}\nfunction App(){return <div>${batch.map((_, i) => `{Chart${i}()}`).join("")}</div>;}`;
  const materialImports = batch.flatMap((p) => p.materialImports ?? []);
  return { ...batch[0], source, materialImports };
}

export function chartViews(probes: Probe[], batches: Probe[][]) {
  const grouped = new Set(batches.flat());
  const singles = probes.filter((p) => !grouped.has(p));
  const views = [...singles.filter((p) => !p.run), ...batches.map(chartPage)];
  return { singles, views };
}

export async function readCharts(page: Page, batch: Probe[]) {
  await settle(page);
  return Promise.all(batch.map((p, i) => page.locator(`#probe${i}`).evaluate(p.read!)));
}

// Compile once, but initialize only the selected view in each fresh browser
// context. In particular, focus, hooks and document queries stay page-local.
function chartProgram(views: Probe[]): Probe {
  const definitions = views.map(
    (view, i) => `function View${i}() { ${view.source}\nreturn App(); }`
  );
  const choices = views.map(
    (view, i) => `if (selected === ${JSON.stringify(view.id)}) return View${i}();`
  );
  return {
    ...views[0],
    imports: views.flatMap((view) => view.imports ?? []),
    materialImports: views.flatMap((view) => view.materialImports ?? []),
    source: `import { readData } from "ziran";
      const selected: string = readData("coverage", "chart", "");
      ${definitions.join("\n")}
      function App() {
        ${choices.join("\n")}
        throw new Error("Unknown chart: " + selected);
      }`
  };
}

export async function prepareCharts(
  browser: Browser,
  probes: Probe[],
  batches: Probe[][],
  scratch: string,
  env: NodeJS.ProcessEnv,
  compiler: string,
  program: (probe: Probe, dir: string) => string
) {
  const { views } = chartViews(probes, batches);
  const dir = fs.mkdtempSync(path.join(scratch, "charts-"));
  const input = path.join(dir, "probe.tsx");
  fs.writeFileSync(input, program(chartProgram(views), dir));
  compileWeb(input, dir, env, compiler);
  const files = new Map<string, Buffer>();
  for (const name of fs.readdirSync(dir)) {
    if (/^view(?:[.-][\w-]+)*\.(?:html|js|mjs|wasm|zx)$/.test(name)) {
      files.set(name, fs.readFileSync(path.join(dir, name)));
    }
  }
  const assets = await serveAssets(files);
  browser.once("disconnected", assets.close);
  async function open(page: Page, id: string) {
    await page.addInitScript((id) => {
      localStorage.setItem("ziran:coverage:main:chart", JSON.stringify(id));
    }, id);
    await page.goto(assets.url + "view.html");
  }
  const drawings = new Map<string, string[]>();
  for (const batch of batches) {
    const page = await browser.newPage();
    try {
      page.setDefaultTimeout(5000);
      // Surface runtime errors even if the app fails before mounting a single node.
      const failed = new Promise<never>((_, reject) => page.once("pageerror", reject));
      const observe = async () => {
        await open(page, batch[0].id);
        await page.locator(`#probe${batch.length - 1}`).waitFor({ state: "attached" });
        return readCharts(page, batch);
      };
      const values = await Promise.race([observe(), failed]);
      batch.forEach((p, i) => drawings.set(p.id, [values[i]]));
    } catch (cause) {
      throw new Error(`Failed chart batch ${batch[0].id} through ${batch.at(-1)!.id}`, {
        cause
      });
    } finally {
      await page.close();
    }
  }
  return { dir, drawings, open };
}
