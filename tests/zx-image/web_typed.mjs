// Exercise a prepared console pack through the native compiler and Chromium.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium } from "playwright-core";

const packs = path.resolve(process.argv[2]);
const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-web-typed-"));
const compiler = path.resolve("build/ziran-compile");
const env = {
  ZIRAN_ROOT: process.cwd(),
  HOME: work,
  PATH: "",
  XDG_CACHE_HOME: path.join(work, "cache"),
  ZIRAN_WEB_STOCK: packs,
  ZIRAN_WEB_TYPED: "compute"
};
const digest = (bytes) => createHash("sha256").update(bytes).digest("hex");
const read = (name) => fs.readFileSync(path.join(work, name));
const source = path.join(work, "test.c");
const args = ["build", source, "--target", "web", "-o", path.join(work, "index")];

function build(base, label = "fib") {
  fs.writeFileSync(
    source,
    `#include <stdio.h>
static unsigned counter = 0x80000001u;
static long long total = 9007199254740993LL;
static double extra = -3.25;
static float step = 0.125f;
static int fib(int n){return n < 2 ? n + ${base} : fib(n-1)+fib(n-2);}
static int compute(int *values){
  counter += values[0]; total -= values[0]; extra += step; step *= 2;
  values[1]=fib(values[0]);return values[1]+1;
}
static void print_result(int n){printf("${label} %d\\n",n);}
int main(void){int values[2];values[0]=20;int result=compute(values);print_result(result+values[1]+fib(10)+(counter==0x80000015u)+
(total==9007199254740973LL)+(extra==-3.125)+(step==0.25f));return 0;}`
  );
  execFileSync(
    "/usr/bin/strace",
    [
      "-f",
      "-qq",
      "-e",
      "trace=execve,execveat,connect",
      "-o",
      path.join(work, "trace"),
      compiler,
      ...args
    ],
    { env }
  );
  const trace = read("trace").toString().trim().split("\n");
  assert.equal(trace.length, 1, trace.join("\n"));
  assert.match(trace[0], /execve\(/);
  const zx = path.join(work, "test.zx");
  execFileSync(compiler, ["build", source, "-o", zx], { env });
  assert.deepEqual(read("index-web.zx"), read("test.zx"));
  return {
    code: read("index-typed.wasm"),
    output: execFileSync("build/ziran-run", [zx], { env, encoding: "utf8" }).trim()
  };
}

let browser;
try {
  const single = build(0);
  const helpers = WebAssembly.Module.imports(new WebAssembly.Module(single.code)).map(
    (i) => i.name
  );
  assert(
    helpers.includes("zx_global_bits") && helpers.includes("zx_set_global_bits"),
    helpers
  );
  const cache = path.join(env.XDG_CACHE_HOME, "ziran", "web-typed");
  const bodies = `${cache}-bodies`;
  const snapshots = fs.readdirSync(bodies);
  assert.equal(snapshots.length, 1);
  const snapshot = path.join(bodies, snapshots[0]);
  const before = fs.readFileSync(snapshot);
  fs.utimesSync(snapshot, 100, 100);
  const slots = fs.readdirSync(cache);
  assert.equal(slots.length, 1);
  const slot = path.join(cache, slots[0]);
  const record = fs.readFileSync(slot);
  assert.deepEqual(record.subarray(128), single.code);
  fs.utimesSync(slot, 100, 100);
  const unrelated = build(0, "changed");
  assert.notEqual(unrelated.output, single.output);
  assert.deepEqual(unrelated.code, single.code);
  assert.equal(fs.statSync(slot).mtimeMs, 100000);
  assert.equal(fs.statSync(snapshot).mtimeMs, 100000);
  assert.equal(fs.readdirSync(cache).length, 1);
  const damaged = Buffer.from(record);
  damaged[damaged.length - 1] ^= 1;
  fs.writeFileSync(slot, damaged);
  assert.deepEqual(build(0), single);
  assert.deepEqual(fs.readFileSync(slot), record);
  const incremental = build(1);
  assert.notDeepEqual(incremental.code, single.code);
  assert.deepEqual(fs.readdirSync(bodies), snapshots);
  const after = fs.readFileSync(snapshot);
  assert.deepEqual(after.subarray(0, 64), before.subarray(0, 64));
  assert.notDeepEqual(after.subarray(128), before.subarray(128));
  // Force relinking with a damaged snapshot, then compare a fully cold build.
  fs.rmSync(cache, { recursive: true });
  fs.writeFileSync(snapshot, after.subarray(0, after.length - 1));
  assert.deepEqual(build(1), incremental);
  assert.deepEqual(fs.readFileSync(snapshot), after);
  fs.rmSync(cache, { recursive: true });
  fs.unlinkSync(snapshot);
  assert.deepEqual(build(1), incremental);
  assert.deepEqual(build(0), single);

  for (const [name, reason] of [
    ["absent", "unknown"],
    ["main", "ambiguous"],
    ["print_result", "unsupported"]
  ]) {
    const result = spawnSync(compiler, args, {
      env: { ...env, ZIRAN_WEB_TYPED: name }
    });
    assert.notEqual(result.status, 0);
    assert.match(
      result.stderr.toString(),
      new RegExp(reason + " compiled ZX function")
    );
    assert.deepEqual(read("index-typed.wasm"), single.code);
  }
  const list = path.join(work, "compiled-functions.txt");
  fs.writeFileSync(
    path.join(work, "ziran.toml"),
    '[package]\nname = "Numbers"\nentry = "test.c"\n'
  );
  const header = "# ziran-compiled-functions-v1\n";
  fs.writeFileSync(list, header + "test.c\tcompute\ntest.c\tfib\n");
  env.ZIRAN_WEB_TYPED = "@selected";
  const edited = build(1);
  const original = build(0);
  assert.equal(original.output, single.output);
  assert.notEqual(edited.output, original.output);
  assert.deepEqual(build(0), original);
  assert.deepEqual(
    WebAssembly.Module.exports(new WebAssembly.Module(original.code)).map(
      (e) => e.name
    ),
    ["run", "run1"]
  );
  // The default stock path must compile the whole list without a toolchain.
  delete env.ZIRAN_WEB_TYPED;
  assert.deepEqual(build(1), edited);
  assert.deepEqual(build(0), original);
  env.ZIRAN_WEB_TYPED = "@selected";
  fs.appendFileSync(list, "test.c\tprint_result\n");
  const bad = spawnSync(compiler, args, { env });
  assert.notEqual(bad.status, 0);
  assert.match(bad.stderr.toString(), /unsupported compiled ZX function/);
  assert.deepEqual(read("index-typed.wasm"), original.code);
  fs.unlinkSync(list);
  browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
  for (const mode of ["original", "image", "code", "probe"]) {
    const page = await browser.newPage();
    const printed = [];
    const errors = [];
    page.on("console", (msg) =>
      (msg.type() === "error" ? errors : printed).push(msg.text())
    );
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route("**/*", (route) => {
      const name = path.basename(new URL(route.request().url()).pathname);
      if (!name.startsWith("index")) {
        return route.fulfill({ status: 204 });
      }
      let body = read(name);
      if (mode === "image" && name === "index-web.zx") {
        body[0] ^= 1;
      }
      if ((mode === "code" || mode === "probe") && name === "index-typed.wasm") {
        body = edited.code;
      }
      // A second real module with the same ABI must change the result when
      // deliberately wired into the page. This distinguishes execution from
      // merely fetching the module and interpreting the original image.
      if (mode === "probe" && name === "index.js") {
        body = body.toString().replace(digest(original.code), digest(edited.code));
      }
      const contentType =
        {
          ".html": "text/html",
          ".js": "text/javascript",
          ".mjs": "text/javascript",
          ".wasm": "application/wasm"
        }[path.extname(name)] ?? "application/octet-stream";
      return route.fulfill({ body, contentType });
    });
    await page.goto("http://127.0.0.1/index.html");
    const deadline = Date.now() + 10000;
    while (!printed.length && !errors.length && Date.now() < deadline) {
      await page.waitForTimeout(25);
    }
    if (mode === "image" || mode === "code") {
      assert.match(errors.join("\n"), /Compiled ZX checksum mismatch/);
      assert.deepEqual(printed, []);
    } else {
      assert.deepEqual(errors, []);
      assert.deepEqual(printed, [mode === "probe" ? edited.output : original.output]);
    }
    await page.close();
  }
  execFileSync(compiler, args, { env: { ...env, ZIRAN_WEB_TYPED: undefined } });
  assert(!fs.existsSync(path.join(work, "index-typed.wasm")));
  console.log(
    "PASS offline direct web Wasm, native parity, execution, checksums, refusals and cleanup"
  );
} finally {
  await browser?.close();
  fs.rmSync(work, { recursive: true, force: true });
}
