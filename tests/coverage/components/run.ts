import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { buildSync } from "esbuild";
import { chromium, type Page } from "playwright-core";
import { buildCompiler } from "../compiler.ts";
import { cases as react } from "../react/cases.ts";
import { cases as mui } from "../mui/cases.ts";

export type Probe = {
  id: string;
  feature: string;
  imports?: string[];
  source: string;
  child?: string;
  steps?: (string | { fill: string; value: string })[];
  read?: (node: HTMLElement) => string;
  expected: string[];
};

const root = path.resolve(import.meta.dirname, "../../..");
const modules = path.join(root, "modules");
const target = "http://127.0.0.1/";

// Compile the same function body against the upstream packages and against
// ZX. Only the imports and the two renderers' mounting contracts differ.
function program(probe: Probe, material: boolean, reference: boolean, dir: string) {
  const hooks = new Set(probe.imports);
  if (!material) {
    hooks.add(probe.feature);
  }
  if (!reference) {
    hooks.add("createRoot");
    if (probe.child) {
      hooks.add("component");
    }
  }
  const api = reference ? "react" : path.relative(dir, path.join(modules, "react"));
  const ui = reference
    ? "@mui/material"
    : path.relative(dir, path.join(modules, "mui/material"));
  const imports =
    `import { ${[...hooks].join(", ")} } from ${JSON.stringify(api)};\n` +
    (material ? `import { ${probe.feature} } from ${JSON.stringify(ui)};\n` : "");
  if (reference) {
    return `${imports}
      import * as React from "react";
      import { createRoot } from "react-dom/client";
      import { flushSync } from "react-dom";
      ${probe.child ? `const Row = ${probe.child};` : ""}
      ${probe.source}
      const root = createRoot(document.getElementById("root"));
      flushSync(() => root.render(<App />));`;
  }
  return `${imports}
    ${probe.child ? `const Row = component(${probe.child});` : ""}
    ${probe.source}
    const render = createRoot(App);
    export default <main className="mui">{render()}</main>;`;
}

async function observe(page: Page, probe: Probe) {
  const trace: string[] = [];
  for (const step of [null, ...(probe.steps ?? [])]) {
    if (typeof step === "string") {
      await page.locator(step).click();
    } else if (step) {
      await page.locator(step.fill).fill(step.value);
    }
    await page.evaluate(
      () =>
        new Promise<void>((done) =>
          requestAnimationFrame(() => requestAnimationFrame(() => done()))
        )
    );
    const node = page.locator("#probe");
    trace.push(
      probe.read ? await node.evaluate(probe.read) : (await node.textContent())!.trim()
    );
  }
  return trace;
}

export async function components(
  reference: { suite: string; sources: { sha256: string; version: string }[] },
  scratch: string,
  env: NodeJS.ProcessEnv
) {
  const material = reference.suite === "mui";
  const name = material ? "@mui/material" : "react";
  const entry = material ? "index.mjs" : "cjs/react.production.js";
  const installed = path.join(root, "node_modules", name);
  const source = fs.readFileSync(path.join(installed, entry));
  assert.equal(
    createHash("sha256").update(source).digest("hex"),
    reference.sources[0].sha256
  );
  assert.equal(
    JSON.parse(fs.readFileSync(path.join(installed, "package.json"), "utf8")).version,
    reference.sources[0].version
  );
  buildCompiler();
  const browser = await chromium.launch({
    executablePath:
      env.CHROMIUM ?? execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    env
  });
  const results = [];
  try {
    for (const probe of material ? mui : react) {
      const { id, feature } = probe;
      const dir = fs.mkdtempSync(path.join(scratch, `${id}-`));
      const bundle = buildSync({
        stdin: {
          contents: program(probe, material, true, dir),
          loader: "tsx",
          resolveDir: root
        },
        define: { "process.env.NODE_ENV": '"production"' },
        bundle: true,
        write: false
      });
      const oracle = await browser.newPage();
      oracle.setDefaultTimeout(3000);
      const errors: string[] = [];
      oracle.on("pageerror", (e) => errors.push(e.message));
      await oracle.setContent('<div id="root"></div>');
      await oracle.addScriptTag({ content: bundle.outputFiles[0].text });
      const expected = await observe(oracle, probe);
      assert.deepEqual(errors, [], `${id} reference errors: ${errors.join(", ")}`);
      assert.deepEqual(expected, probe.expected, `${id} reference behavior changed`);
      await oracle.close();
      const input = path.join(dir, "probe.tsx");
      fs.writeFileSync(input, program(probe, material, false, dir));
      const page = await browser.newPage();
      page.setDefaultTimeout(3000);
      page.on("pageerror", (e) => errors.push(e.message));
      let stage = "compile";
      try {
        execFileSync(
          path.join(root, "build/ziran-compile"),
          ["build", input, "--target", "web", "-o", path.join(dir, "view")],
          {
            cwd: root,
            env: { ...env, ZIRAN_ROOT: root, BUILD_DIR: path.join(root, "build") },
            stdio: "pipe",
            timeout: 30000
          }
        );
        stage = "browser";
        await page.route(target + "**", (route) => {
          const file = path.join(
            dir,
            path.basename(new URL(route.request().url()).pathname)
          );
          return fs.existsSync(file)
            ? route.fulfill({ path: file })
            : route.fulfill({ status: 404 });
        });
        await page.goto(target + "view.html");
        const actual = await observe(page, probe);
        assert.deepEqual(errors, []);
        assert.deepEqual(actual, expected);
        results.push({
          id,
          feature,
          status: "pass" as const,
          backends: { compile: "pass", browser: "pass" }
        });
      } catch (error) {
        const detail = [...errors, String(error)]
          .join("\n")
          .replaceAll(dir + "/", "")
          .replaceAll(root + "/", "")
          .trim()
          .slice(0, 800);
        results.push({
          id,
          feature,
          status: "fail" as const,
          backends:
            stage === "compile"
              ? { compile: "fail" }
              : { compile: "pass", browser: "fail" },
          detail
        });
      } finally {
        await page.close();
      }
    }
  } finally {
    await browser.close();
  }
  return results;
}
