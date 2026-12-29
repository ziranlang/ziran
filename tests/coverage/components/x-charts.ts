import fs from "node:fs";
import path from "node:path";
import type { Browser, Page } from "playwright-core";
import { compileWeb, openWeb, settle } from "./browser.ts";
import type { Probe } from "./run.ts";

// Fixed-size, read-only charts can share one web compilation and layout. Keep
// interactions, document-wide queries and responsive charts on their own page.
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

export function chartPage(batch: Probe[]): Probe {
  const definitions = batch.map((p, i) =>
    p.source
      .replace("function App()", `function Chart${i}()`)
      .replace('id="probe"', `id="probe${i}"`)
  );
  const source = `${definitions.join("\n")}\nfunction App(){return <div>${batch.map((_, i) => `{Chart${i}()}`).join("")}</div>;}`;
  const materialImports = batch.flatMap((p) => p.materialImports ?? []);
  return { ...batch[0], source, materialImports };
}

export async function readCharts(page: Page, batch: Probe[]) {
  await settle(page);
  return Promise.all(batch.map((p, i) => page.locator(`#probe${i}`).evaluate(p.read!)));
}

export async function chartDrawings(
  browser: Browser,
  batches: Probe[][],
  scratch: string,
  env: NodeJS.ProcessEnv,
  compiler: string,
  program: (probe: Probe, dir: string) => string
) {
  const drawings = new Map<string, string[]>();
  for (const batch of batches) {
    const dir = fs.mkdtempSync(path.join(scratch, "charts-"));
    const input = path.join(dir, "probe.tsx");
    fs.writeFileSync(input, program(chartPage(batch), dir));
    compileWeb(input, dir, env, compiler);
    const page = await browser.newPage();
    try {
      page.setDefaultTimeout(5000);
      // Surface runtime errors even if the app fails before mounting a single node.
      const failed = new Promise<never>((_, reject) => page.once("pageerror", reject));
      const observe = async () => {
        await openWeb(page, dir);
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
  return drawings;
}
