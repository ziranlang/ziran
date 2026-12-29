import fs from "node:fs";
import path from "node:path";
import type { Browser } from "playwright-core";
import { compileWeb, openWeb, settle } from "./browser.ts";
import type { Probe } from "./run.ts";

// Fixed-size, read-only charts can share one web compilation and layout. Keep
// interactions, document-wide queries and responsive charts on their own page.
export async function chartDrawings(
  browser: Browser,
  probes: Probe[],
  scratch: string,
  env: NodeJS.ProcessEnv,
  compiler: string,
  program: (probe: Probe, dir: string) => string
) {
  const drawings = new Map<string, string[]>();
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
  for (let start = 0; start < charts.length; start += 24) {
    const batch = charts.slice(start, start + 24);
    if (batch.length < 2) {
      break;
    }
    const dir = fs.mkdtempSync(path.join(scratch, "charts-"));
    const input = path.join(dir, "probe.tsx");
    const definitions = batch.map((p, i) =>
      p.source
        .replace("function App()", `function Chart${i}()`)
        .replace('id="probe"', `id="probe${i}"`)
    );
    const source = `${definitions.join("\n")}\nfunction App(){return <div>${batch.map((_, i) => `{Chart${i}()}`).join("")}</div>;}`;
    const materialImports = batch.flatMap((p) => p.materialImports ?? []);
    fs.writeFileSync(input, program({ ...batch[0], source, materialImports }, dir));
    compileWeb(input, dir, env, compiler);
    const page = await browser.newPage();
    try {
      page.setDefaultTimeout(5000);
      const errors: Error[] = [];
      page.on("pageerror", (e) => errors.push(e));
      await openWeb(page, dir);
      await page.locator(`#probe${batch.length - 1}`).waitFor({ state: "attached" });
      await settle(page);
      for (const [i, p] of batch.entries()) {
        drawings.set(p.id, [await page.locator(`#probe${i}`).evaluate(p.read!)]);
      }
      if (errors.length) {
        throw errors[0];
      }
    } finally {
      await page.close();
    }
  }
  return drawings;
}
