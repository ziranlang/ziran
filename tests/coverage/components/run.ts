import { strict as assert } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import { buildSync } from "esbuild";
import {
  compileWeb,
  launchBrowser,
  openWeb,
  root,
  settle,
  target,
  verifyReference
} from "./browser.ts";
import type { Browser, Page } from "playwright-core";
import { buildCompiler } from "../compiler.ts";
import { cases as react } from "../react/cases.ts";
import { cases as mui } from "../mui/cases.ts";

type Step =
  | string
  | { fill: string; value: string }
  | { press: string; key: string }
  | { key: string }
  | { hover: string };

export type Probe = {
  id: string;
  feature: string;
  imports?: string[];
  materialImports?: string[];
  source: string;
  child?: string;
  steps?: Step[];
  selector?: string;
  ready?: string[];
  detached?: string[];
  read?: (node: HTMLElement) => string;
  expected: string[];
};

const modules = path.join(root, "modules");

// Import the API under test first, before helpers that a compound view needs.
function dependencies(probe: Probe, material: boolean) {
  const hooks = material ? [] : [probe.feature];
  const widgets = material ? [probe.feature] : [];
  return {
    hooks: [...new Set([...hooks, ...(probe.imports ?? [])])],
    widgets: [...new Set([...widgets, ...(probe.materialImports ?? [])])]
  };
}

function program(probe: Probe, material: boolean, dir: string) {
  const { hooks, widgets } = dependencies(probe, material);
  hooks.push("createRoot");
  if (probe.child) {
    hooks.push("component");
  }
  function from(names: string[], entry: string) {
    const relative = path.relative(dir, path.join(modules, entry));
    return `import { ${names.join(", ")} } from ${JSON.stringify(relative)};`;
  }
  return `${material ? from(widgets, "mui/material") : ""}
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

// Bundle the pinned libraries once. Only the selected case is initialized in
// each fresh document, including any module-scope counters, refs and promises.
function referenceBundle(probes: Probe[], material: boolean) {
  const cases = probes.map((probe) => {
    const { hooks, widgets } = dependencies(probe, material);
    return `${JSON.stringify(probe.id)}: () => {
      const { ${hooks.join(", ")} } = React;
      ${material ? `const { ${widgets.join(", ")} } = Material;` : ""}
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
      ${material ? 'import * as Material from "@mui/material";' : ""}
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

async function references(browser: Browser, probes: Probe[], material: boolean) {
  const script = Buffer.from(referenceBundle(probes, material));
  const page = await browser.newPage();
  page.setDefaultTimeout(5000);
  const errors: string[] = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route(target + "**", (route) => {
    const { pathname } = new URL(route.request().url());
    if (pathname === "/reference.js") {
      return route.fulfill({ contentType: "text/javascript", body: script });
    }
    if (pathname === "/") {
      return route.fulfill({
        contentType: "text/html",
        body: '<!doctype html><div id="root"></div><script src="/reference.js"></script>'
      });
    }
    return route.fulfill({ status: 404 });
  });
  const observations = new Map<string, string[]>();
  const failures: string[] = [];
  for (const probe of probes) {
    errors.length = 0;
    try {
      await page.goto(`${target}?case=${encodeURIComponent(probe.id)}`);
      assert.deepEqual(errors, []);
      const expected = await observe(page, probe);
      assert.deepEqual(errors, []);
      assert.deepEqual(expected, probe.expected);
      observations.set(probe.id, expected);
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
  env: NodeJS.ProcessEnv
) {
  const material = reference.suite === "mui";
  verifyReference(reference);
  buildCompiler();
  const browser = await launchBrowser(env);
  const results = [];
  try {
    const probes = material ? mui : react;
    const observations = await references(browser, probes, material);
    for (const probe of probes) {
      const { id, feature } = probe;
      const expected = observations.get(id)!;
      const dir = fs.mkdtempSync(path.join(scratch, `${id}-`));
      const input = path.join(dir, "probe.tsx");
      fs.writeFileSync(input, program(probe, material, dir));
      const errors: string[] = [];
      const actual: string[] = [];
      let page: Page | undefined;
      try {
        compileWeb(input, dir, env);
        page = await browser.newPage();
        page.setDefaultTimeout(5000);
        page.on("pageerror", (e) => errors.push(e.message));
        await openWeb(page, dir);
        await observe(page, probe, actual);
        assert.deepEqual(errors, []);
        assert.deepEqual(actual, expected);
        results.push({
          id,
          feature,
          expected,
          actual,
          status: "pass" as const,
          backends: { compile: "pass", browser: "pass" }
        });
      } catch (error) {
        // Infrastructure failures cannot establish behavior for an API.
        if (!page && typeof (error as { status?: number }).status !== "number") {
          throw error;
        }
        const detail = [...errors, String(error)]
          .join("\n")
          .replaceAll(dir + "/", "")
          .replaceAll(root + "/", "")
          .trim()
          .slice(0, 800);
        results.push({
          id,
          feature,
          expected,
          actual,
          status: "fail" as const,
          backends: page ? { compile: "pass", browser: "fail" } : { compile: "fail" },
          detail
        });
      } finally {
        await page?.close();
      }
    }
  } finally {
    await browser.close();
  }
  return results;
}
