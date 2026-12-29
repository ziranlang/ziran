import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createReadStream, existsSync, readFileSync, statSync } from "node:fs";
import { createServer } from "node:http";
import { extname, resolve, sep } from "node:path";
import { chromium } from "playwright-core";

const root = resolve("site");
const types = {
  ".html": "text/html",
  ".css": "text/css",
  ".js": "text/javascript",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".wasm": "application/wasm"
};
const server = createServer((request, response) => {
  const path = resolve(root, "." + new URL(request.url, "http://localhost").pathname);
  if (!path.startsWith(root + sep) || !existsSync(path) || !statSync(path).isFile()) {
    response.writeHead(404).end();
    return;
  }
  response.setHeader(
    "Content-Type",
    types[extname(path)] ?? "application/octet-stream"
  );
  createReadStream(path).pipe(response);
});
const files = ["main.ts", "main.js", "main.py", "main.lua", "Main.java", "main.c"];
const tasks = ["color", "time", "csv"];
const outputs = new Map();
for (const name of tasks) {
  for (const file of files) {
    const path = `examples/core/${name}/${file}`;
    outputs.set(
      path,
      execFileSync("./ziran", ["run", path], { encoding: "utf8" }).trimEnd()
    );
  }
}
const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium"
});

async function checkLandscape(page) {
  const terrain = page.getByRole("slider", { name: "Terrain height" });
  const ridge = page.locator("#ridges > path").first();
  const initial = await ridge.getAttribute("d");
  assert.ok(initial);
  await terrain.press("ArrowRight");
  assert.notEqual(await ridge.getAttribute("d"), initial);
  await terrain.press("ArrowLeft");
  assert.equal(await ridge.getAttribute("d"), initial);

  const motion = () =>
    page
      .locator(".print .sun, .print .birds")
      .evaluateAll((nodes) =>
        nodes.map((node) => getComputedStyle(node).animationName)
      );
  await page.emulateMedia({ reducedMotion: "reduce" });
  assert.deepEqual(await motion(), ["none", "none"]);
  await page.emulateMedia({ reducedMotion: "no-preference" });
  assert.deepEqual(await motion(), ["rise", "flight"]);
  assert.equal(await page.locator(".demo iframe").count(), 0);
}

try {
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const base = `http://127.0.0.1:${server.address().port}`;
  for (const width of [390, 1440]) {
    const page = await browser.newPage({
      viewport: { width, height: 900 },
      permissions: ["clipboard-read", "clipboard-write"]
    });
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    for (const route of ["index", "get-started", "examples"]) {
      await page.goto(`${base}/${route}.html`);
      const picker = page.locator(".sampler");
      if (route === "index") {
        await checkLandscape(page);
      } else {
        assert.equal(await picker.locator("input:checked").inputValue(), "java");
        assert.equal(await picker.locator("#sample-task").inputValue(), "csv");
      }
      for (const task of tasks) {
        await picker.locator("#sample-task").selectOption(task);
        for (const [i, file] of files.entries()) {
          await picker.locator("label span").nth(i).click();
          const path = `examples/core/${task}/${file}`;
          assert.equal(
            await picker.locator('pre[aria-label="Source code"] code').textContent(),
            readFileSync(path, "utf8").trimEnd(),
            path
          );
          assert.equal(
            await picker.locator("samp").textContent(),
            outputs.get(path),
            path
          );
          assert(
            (await picker.locator("a").first().getAttribute("href")).endsWith(path)
          );
          assert.equal(
            await picker.locator(".sample-run").textContent(),
            `./ziran run ${path}`
          );
          for (const code of await page
            .locator("[data-command],[data-check],[data-build]")
            .all()) {
            assert((await code.textContent()).includes(path));
          }
          assert(
            await page.evaluate(
              () => document.documentElement.scrollWidth <= innerWidth
            )
          );
          for (const link of await picker.locator(".sample-links a").all()) {
            assert(existsSync("site/" + (await link.getAttribute("href"))));
          }
        }
      }
      await picker.locator(".compare summary").click();
      await picker.locator(".compare select").selectOption("python");
      assert.equal(
        await picker.locator(".compare code").textContent(),
        readFileSync("examples/core/csv/main.py", "utf8").trimEnd()
      );
      await picker.locator(".sample-result summary").click();
      for (const [i, selector] of [
        'pre[aria-label="Source code"] code',
        ".sample-run"
      ].entries()) {
        await picker.locator("button").nth(i).click();
        assert.equal(
          await page.evaluate(() => navigator.clipboard.readText()),
          await picker.locator(selector).textContent()
        );
      }
      await picker.locator("input:checked").press("ArrowLeft");
      assert.equal(await picker.locator("input:checked").inputValue(), "java");
      console.log(
        `${route}, ${width}px: ${outputs.size} examples, copy and keyboard checks passed`
      );
    }
    assert.deepEqual(errors, []);
    await page.close();
  }
} finally {
  await browser.close();
  server.close();
}
