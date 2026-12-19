// Focused numeric-linker regression and bounded A/B; never replaces run.mjs scores.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import { build } from "esbuild";
import { chromium } from "playwright-core";
import { readerSetup } from "../../../src/zx/reader.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const browserPath = process.env.CHROMIUM || "/usr/bin/chromium";
const options = {};
for (let i = 2; i < process.argv.length; i += 2) {
  assert.ok(
    [
      "--image",
      "--reference",
      "--control",
      "--work",
      "--consumer",
      "--expected"
    ].includes(process.argv[i])
  );
  assert.ok(process.argv[i + 1]);
  options[process.argv[i].slice(2)] = path.resolve(process.argv[i + 1]);
}
for (const name of ["image", "reference", "control", "work"]) {
  assert.ok(options[name], `Missing --${name}`);
}
assert.equal(
  !!options.consumer,
  !!options.expected,
  "Supply --consumer and --expected together"
);
assert.ok(
  !fs.existsSync(options.work),
  "Use a fresh work directory; check saved job receipts first"
);
const available =
  Number(fs.readFileSync("/proc/meminfo", "utf8").match(/^MemAvailable:\s+(\d+)/m)[1]) *
  1024;
assert.ok(available >= 6 * 1024 ** 3, "Need 4 GiB task allowance plus 2 GiB headroom");
fs.mkdirSync(options.work, { recursive: true });
const hash = (file) => createHash("sha256").update(fs.readFileSync(file)).digest("hex");

function inputs() {
  const names = fs
    .readdirSync(path.join(root, "src/platform/web"), { recursive: true })
    .filter((name) => name.endsWith(".ts"))
    .map((name) => path.join(root, "src/platform/web", name));
  return Object.fromEntries(
    [
      ...names,
      path.join(root, "src/zx/format.ts"),
      path.join(root, "src/zx/opcodes.ts"),
      path.join(root, "src/zx/reader.ts"),
      path.join(root, "package-lock.json"),
      path.join(root, "build/ziran-compile"),
      browserPath,
      ...(browserPath === "/usr/bin/chromium" ? ["/usr/lib/chromium/chromium"] : []),
      options.image,
      options.reference,
      options.control,
      options.consumer,
      options.expected,
      import.meta.filename
    ]
      .filter(Boolean)
      .sort()
      .map((name) => [name, hash(name)])
  );
}

const before = inputs();
fs.writeFileSync(
  path.join(options.work, "submitted.json"),
  JSON.stringify({ command: process.argv, before }, null, 2)
);
const reference = JSON.parse(fs.readFileSync(options.reference, "utf8"));
assert.equal(reference.workloads.length, 9);
const expected = reference.workloads.map((row) => row.wasm4[0].hashes);
assert.ok(expected.every((hashes) => hashes.length === 7));
const setup = readerSetup();

async function bundle(control, consumer = false) {
  return (
    await build({
      loader: { ".wasm": "binary" },
      target: "es2022",
      format: "esm",
      bundle: true,
      write: false,
      stdin: {
        resolveDir: root,
        contents:
          setup +
          `
      import {Runtime} from './src/platform/web/runtime.ts';
      import {decode} from './src/zx/format.ts';
      const program=decode(new Uint8Array(await (await fetch('/bench.zx')).arrayBuffer()));
      const output=[];
      const runtime=new Runtime(program,{write:(text,kind)=>output.push(kind==='line'?text+'\\n':text)}); await runtime.prepare();
      const id=program.strings[program.modules[program.root].id];
      ${consumer ? "const main=runtime.export(id,'main');window.runConsumer=()=>{main();return output.join('');};" : "window.cart={draw:runtime.export(id,'batch'),reset:runtime.export(id,'clear'),checksum:runtime.export(id,'check')};"}
      window.startProfile=()=>{
        const counts={attempts:0,success:0,rejected:0,interpreted:0,kernels:{}};
        for(const key of Object.keys(runtime.numeric||{})){
          const original=runtime.numeric[key];
          runtime.numeric[key]=(...args)=>{counts.attempts++;const result=original(...args);
            if(result===false)counts.rejected++;else{counts.success++;counts.kernels[key]=(counts.kernels[key]||0)+1;}return result;};
        }
        const execute=runtime.execute.bind(runtime);
        runtime.execute=(...args)=>{counts.interpreted++;return execute(...args);};
        window.readProfile=()=>JSON.parse(JSON.stringify(counts));
      };
      window.scope={image:program.functions.length,javascript:Object.keys(runtime.compiled||{}).length,
        candidates:runtime.numericCandidates.length,roots:Object.keys(runtime.numeric||{}).length};
    `
      },
      ...(control
        ? {
            plugins: [
              {
                name: "control",
                setup(build) {
                  build.onLoad({ filter: /numeric\.ts$/ }, () => ({
                    contents: fs.readFileSync(options.control, "utf8"),
                    loader: "ts"
                  }));
                }
              }
            ]
          }
        : {})
    })
  ).outputFiles[0].text;
}

async function measure(script, diagnostic, consumer = false) {
  const browser = await chromium.launch({
    executablePath: browserPath,
    headless: true
  });
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on("pageerror", (error) => errors.push(error.stack));
    await page.route("**/*", (route) => {
      const url = new URL(route.request().url());
      const headers = {
        "Cross-Origin-Opener-Policy": "same-origin",
        "Cross-Origin-Embedder-Policy": "require-corp"
      };
      if (url.pathname === "/bench.zx") {
        return route.fulfill({
          path: consumer ? options.consumer : options.image,
          headers
        });
      }
      if (url.pathname === "/") {
        return route.fulfill({
          body: `<script type="module">${script}</script>`,
          contentType: "text/html",
          headers
        });
      }
      return route.abort();
    });
    await page.goto("http://127.0.0.1/");
    await page.waitForFunction(
      consumer ? () => !!window.runConsumer : () => !!window.cart,
      null,
      { timeout: 30000 }
    );
    if (consumer) {
      const result = await page.evaluate(() => {
        window.startProfile();
        return {
          output: window.runConsumer(),
          scope: window.scope,
          profile: window.readProfile()
        };
      });
      assert.deepEqual(errors, []);
      return { ...result, chromium: browser.version() };
    }
    const result = await page.evaluate(
      ({ expected, diagnostic }) => {
        if (!crossOriginIsolated) {
          throw Error("Missing isolated high resolution timer");
        }
        if (diagnostic) {
          window.startProfile();
        }
        const { draw, reset, checksum } = window.cart;
        const rows = [];
        for (let task = 0; task < 9; task++) {
          const ms = [],
            hashes = [],
            profiles = [];
          for (let seed = 0; seed < 7; seed++) {
            reset();
            const before = diagnostic ? window.readProfile() : undefined;
            const start = performance.now();
            draw(task, seed);
            const elapsed = performance.now() - start;
            // Reset and checksum have their own kernels. Count only draw here.
            if (diagnostic) {
              const after = window.readProfile();
              profiles.push(
                Object.fromEntries(
                  ["attempts", "success", "rejected", "interpreted"].map((key) => [
                    key,
                    after[key] - before[key]
                  ])
                )
              );
            }
            const value = checksum() >>> 0;
            if (value !== expected[task][seed]) {
              throw Error(
                `Framebuffer mismatch task=${task} seed=${seed}: ${value} != ${expected[task][seed]}`
              );
            }
            hashes.push(value);
            if (seed >= 2) {
              ms.push(elapsed);
            }
          }
          rows.push({ ms, hashes, profiles });
        }
        return {
          scope: window.scope,
          rows,
          profile: diagnostic ? window.readProfile() : undefined
        };
      },
      { expected, diagnostic }
    );
    assert.deepEqual(errors, []);
    return { ...result, chromium: browser.version() };
  } finally {
    await browser.close();
  }
}

try {
  const candidate = await bundle(false),
    control = await bundle(true);
  fs.writeFileSync(path.join(options.work, "candidate.js"), candidate);
  fs.writeFileSync(path.join(options.work, "control.js"), control);
  const diagnostic = await measure(candidate, true);
  assert.ok(diagnostic.scope.roots > 0 && diagnostic.profile.success > 0);
  assert.equal(diagnostic.profile.interpreted, 0);
  for (const [task, row] of diagnostic.rows.entries()) {
    assert.equal(row.profiles.length, 7);
    for (const [seed, profile] of row.profiles.entries()) {
      assert.ok(
        profile.success > 0,
        `No numeric draw entry for task=${task} seed=${seed}`
      );
    }
  }
  let consumer;
  if (options.consumer) {
    consumer = await measure(await bundle(false, true), true, true);
    assert.equal(consumer.output, fs.readFileSync(options.expected, "utf8"));
    assert.ok(
      consumer.profile.success > 0,
      "second consumer must actually enter a numeric kernel"
    );
    assert.equal(consumer.profile.interpreted, 0);
  }
  const pairs = [];
  for (let pair = 0; pair < 2; pair++) {
    const result = {};
    for (const name of pair % 2 ? ["candidate", "control"] : ["control", "candidate"]) {
      result[name] = await measure(name === "candidate" ? candidate : control, false);
    }
    pairs.push(result);
  }
  const median = (values) => {
    const sorted = values.toSorted((a, b) => a - b),
      n = sorted.length;
    return (sorted[Math.floor((n - 1) / 2)] + sorted[Math.floor(n / 2)]) / 2;
  };
  const ratios = reference.workloads.map((row, i) => {
    const control_ms = median(pairs.flatMap((pair) => pair.control.rows[i].ms));
    const candidate_ms = median(pairs.flatMap((pair) => pair.candidate.rows[i].ms));
    assert.ok(control_ms > 0 && candidate_ms > 0);
    return {
      name: row.name,
      control_ms,
      candidate_ms,
      candidate_over_control: candidate_ms / control_ms
    };
  });
  const after = inputs();
  assert.deepEqual(after, before);
  const report = {
    kind: "Focused linker diagnostic, identical cartridge image; not a full current benchmark score",
    options,
    before,
    after,
    diagnostic,
    consumer,
    pairs,
    ratios,
    candidate_over_control: Math.exp(
      ratios.reduce((sum, row) => sum + Math.log(row.candidate_over_control), 0) /
        ratios.length
    )
  };
  fs.writeFileSync(
    path.join(options.work, "report.json"),
    JSON.stringify(report, null, 2) + "\n"
  );
  console.log(
    JSON.stringify({
      scope: diagnostic.scope,
      profile: diagnostic.profile,
      ratios,
      candidate_over_control: report.candidate_over_control
    })
  );
} catch (error) {
  fs.writeFileSync(
    path.join(options.work, "failed.json"),
    JSON.stringify({ error: String(error), before, after: inputs() }, null, 2)
  );
  throw error;
}
