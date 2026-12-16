// Compare one immutable ZX image on Linux, in Chromium, and on an Android device.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { buildSync } from "esbuild";
import { readerSetup } from "../../../src/zx/reader.ts";
import { chromium } from "playwright-core";

const root = path.resolve(import.meta.dirname, "../../..");
const output = process.argv[2];
assert(output && !path.resolve(output).startsWith(root + path.sep));
const { ANDROID_SERIAL, ANDROID_PHYSICAL_SERIAL, ANDROID_NDK_HOME } = process.env;
assert(
  ANDROID_SERIAL && ANDROID_PHYSICAL_SERIAL && ANDROID_NDK_HOME,
  "Set the resolved device endpoint, physical serial and Android NDK path"
);

function run(name, ...args) {
  return execFileSync(name, args, {
    cwd: root,
    timeout: 150000,
    encoding: "utf8",
    maxBuffer: 10 * 1024 * 1024,
    env: { ...process.env, ZIRAN_ROOT: root }
  }).trimEnd();
}

const adb = (...args) => run("adb", "-s", ANDROID_SERIAL, ...args);
assert.equal(adb("shell", "getprop", "ro.serialno"), ANDROID_PHYSICAL_SERIAL);
const abi = adb("shell", "getprop", "ro.product.cpu.abi");
const api = adb("shell", "getprop", "ro.build.version.sdk");
const arch = {
  "armeabi-v7a": "armv7a-linux-androideabi",
  "arm64-v8a": "aarch64-linux-android",
  x86_64: "x86_64-linux-android"
}[abi];
assert(arch && Number(api) >= 26);
const ndk = path.join(
  ANDROID_NDK_HOME,
  "toolchains/llvm/prebuilt/linux-x86_64/bin",
  arch + "26-clang"
);
const digest = (file) =>
  createHash("sha256").update(fs.readFileSync(file)).digest("hex");
const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-parity-"));
const file = (name) => path.join(work, name);
let browser;
try {
  const base = run("git", "rev-parse", "HEAD");
  run("make", "-s", "-j1", "build/ziran-compile", "build/ziran-run");
  for (const name of ["ziran-compile", "ziran-run"]) {
    fs.copyFileSync(path.join(root, "build", name), file(name));
  }
  const compiler = file("ziran-compile");
  const program = `const prices = new Map([['tea', 135], ['coffee', 260]]);
    const basket = [{name:'tea', qty:2},{name:'coffee', qty:1}];
    const total = () => basket.reduce((sum,row) => sum + prices.get(row.name)*row.qty,0);
    print('basket='+total());
    basket[0].qty++;
    print('quantity-update='+total());
    const receipt=JSON.stringify(basket);
    print('receipt='+JSON.parse(receipt).map(row=>row.name+':'+row.qty).join(','));
    const coupon = percent => cost => Math.round(cost*(100-percent)/100);
    print('coupon='+coupon(10)(total()));
    print('currency='+ (total()/100).toFixed(2));
    print('unicode='+[...'café 🍵'].length);
    print('integer-limit='+String(9007199254740993n+20n));
    print('sign='+Object.is(0,-0));
    const rows = new Set(basket.map(row=>row.name));
    rows.add('tea'); print('deduplication='+rows.size);
    let state = 'open';
    try { JSON.parse('bad receipt'); } catch (e) { state = e instanceof SyntaxError ? 'declined' : 'unexpected'; }
    finally { state += '-closed'; }
    print('invalid-receipt='+state);
    basket.splice(0,1); print('remove='+total());
    print('nullable-label='+(basket[1]?.name ?? 'empty'));`;
  const expected = [];
  new Function("print", '"use strict";\n' + program)((s) => expected.push(s));
  assert.equal(expected.length, 12);
  fs.writeFileSync(
    file("checkout.mjs"),
    `import {print} from "ziran";\nexport function main(){\n${program}\n}\n`
  );
  const image = file("checkout.zx");
  const ir = file("checkout.ll");
  run(compiler, "build", file("checkout.mjs"), "-o", image);
  run(compiler, "emit-native", image, "-o", ir);
  const core = run(
    "make",
    "-s",
    "--eval",
    "parity-inputs: ; @echo $(ZX_CORE) $(ZX_POSIX_HOST) src/zx/execute.c",
    "parity-inputs"
  ).split(/\s+/);
  assert(core.length > 3 && core.every((name) => /^src\/[\w/]+\.c$/.test(name)));
  const sources = [...core, "src/zx/compiled.c", "src/zx/compiled_main.c"];
  const flags = ["-std=gnu11", "-O1", "-DZIRAN_NATIVE", "-Isrc"];
  const compile = ["-c", "-O2", "-Wno-override-module", ir, "-o"];
  const linuxObject = file("linux.o");
  const androidObject = file("android.o");
  const inputs = {
    runner: digest(import.meta.filename),
    compiler: digest(compiler),
    interpreter: digest(file("ziran-run")),
    image: digest(image),
    ir: digest(ir)
  };
  const runtime = () =>
    Object.fromEntries(sources.map((f) => [f, digest(path.join(root, f))]));
  const before = runtime();
  run("clang", ...compile, linuxObject);
  run(
    process.env.CC ?? "cc",
    ...flags,
    linuxObject,
    ...sources,
    "-lm",
    "-o",
    file("linux")
  );
  run(ndk, ...compile, androidObject);
  run(ndk, ...flags, androidObject, ...sources, "-lm", "-llog", "-o", file("android"));
  assert.deepEqual(before, runtime(), "Runtime changed during native builds");
  Object.assign(inputs, before, {
    linux: digest(file("linux")),
    android: digest(file("android"))
  });
  const values = { zx: run(file("ziran-run"), image), native: run(file("linux")) };
  const remote = adb(
    "shell",
    "mktemp",
    "-d",
    "/data/local/tmp/ziran-coverage.XXXXXXXX"
  );
  assert(/^\/data\/local\/tmp\/ziran-coverage\.[a-zA-Z0-9]+$/.test(remote));
  try {
    adb("push", file("android"), remote + "/checkout");
    adb("shell", "chmod", "700", remote + "/checkout");
    values.android = adb("shell", remote + "/checkout");
  } finally {
    adb("shell", "rm", "-f", remote + "/checkout");
    adb("shell", "rmdir", remote);
  }
  const bundle = buildSync({
    loader: { ".wasm": "binary" },
    target: "es2022",
    stdin: {
      contents:
        readerSetup() +
        `import {Runtime} from './src/platform/web/runtime.ts';
      import {decode} from './src/zx/format.ts';
      window.observations = async () => {
        const bytes = new Uint8Array(await (await fetch('/checkout.zx')).arrayBuffer());
        const lines = [];
        await new Runtime(decode(bytes), {write:s=>lines.push(s)}).start();
        return lines.join('\\n');
      };`,
      resolveDir: root
    },
    bundle: true,
    platform: "browser",
    write: false
  }).outputFiles[0];
  inputs.browser = createHash("sha256").update(bundle.contents).digest("hex");
  browser = await chromium.launch({
    headless: true,
    executablePath: process.env.CHROMIUM ?? run("which", "chromium")
  });
  const page = await browser.newPage();
  await page.route("http://127.0.0.1/**", (route) =>
    route.request().url().endsWith("/checkout.zx")
      ? route.fulfill({ path: image })
      : route.fulfill({
          contentType: "text/html",
          body: "<!doctype html><title>Parity</title>"
        })
  );
  await page.goto("http://127.0.0.1/");
  await page.addScriptTag({ content: bundle.text });
  values.browser = await page.evaluate(() => window.observations());
  const results = expected.map((line, i) => {
    const id = line.split("=")[0];
    const backends = {};
    const details = [];
    for (const [target, text] of Object.entries(values)) {
      const list = text.split(/\r?\n/);
      backends[target] =
        list[i] === line && list.length === expected.length ? "pass" : "fail";
      details.push(
        `${target} ${list[i] ?? "no output"}${list.length === expected.length ? "" : ` (${list.length} lines)`}`
      );
    }
    const status = Object.values(backends).every((state) => state === "pass")
      ? "pass"
      : "fail";
    return {
      id,
      expected: line,
      status,
      detail: `Expected ${line} · ${details.join(" · ")}`,
      backends
    };
  });
  const scope = `One checkout workflow compiled once. Compare its ordered output with Node ${process.version} on the Linux ZX interpreter, generated Linux native binary, Chromium ${browser.version()} portable runtime and generated Android ${abi} executable on a physical device (API ${api}). This measures headless program output, excluding Android UI and system integrations.`;
  fs.writeFileSync(
    output,
    JSON.stringify(
      {
        base,
        inputs,
        measured: new Date().toISOString(),
        suites: [{ name: "checkout", title: "Cross-platform checkout", scope, results }]
      },
      null,
      2
    ) + "\n"
  );
  console.log(
    results.filter((r) => r.status === "pass").length,
    "/",
    results.length,
    "matched on all four targets"
  );
} finally {
  await browser?.close();
  fs.rmSync(work, { recursive: true, force: true });
}
