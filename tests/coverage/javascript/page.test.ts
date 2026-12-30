import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { prepareLibrary } from "./library.ts";
import { Probes } from "../typescript/probes.ts";
import { decode } from "../../../src/zx/format.ts";
import {
  useCExecutor,
  usesPage,
  webBindings
} from "../../../src/platform/web/execution.ts";
import { scriptProgram, test262Count } from "../conformance/scripts.ts";
import { freezeWorker, webArguments } from "../freeze.ts";
import { freezeNativeRuntime, nativeLinker } from "../native.ts";

test("large page images report the count from a delayed Test262 completion", () => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "test262-page-"));
  const env = { ...process.env, ZIRAN_ROOT: root };
  try {
    const worker = path.join(dir, "worker.mjs"),
      file = path.join(dir, "case.js"),
      image = path.join(dir, "case.zx");
    freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
    // The page must stay attached after main returns. Use a payload large
    // enough to expose per-byte serialization under the normal worker limit.
    const payload = "abcdefg".repeat(131072);
    const source = `const data=${JSON.stringify(payload)};
 setTimeout(() => {
   if (document.body && data.length === ${payload.length}) __checks++;
   $DONE();
 }, 0);`;
    const program = scriptProgram(
      { source, async: true, includes: [] },
      "let __checks = 0;"
    );
    fs.writeFileSync(
      file,
      `import {print} from "ziran";export function main(){\n${program}\n}`
    );
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", file, "-o", image],
      { cwd: root, env }
    );
    const bytes = fs.readFileSync(image);
    const bindings = webBindings(decode(bytes));
    assert.ok(bytes.length > 700000, `Image has ${bytes.length} bytes`);
    assert.ok(usesPage(bindings) && !useCExecutor(bindings));
    const result = execFileSync(
      process.execPath,
      ["--max-old-space-size=192", worker, image, "--test262-async"],
      { cwd: root, env, encoding: "utf8", timeout: 30000 }
    );
    assert.equal(test262Count(result.replace(/\n$/, ""), true), "1");
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("isolated Test262 pages expose shared memory and reject blocking waits", () => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "test262-window-"));
  const env = { ...process.env, ZIRAN_ROOT: root };
  try {
    const worker = path.join(dir, "worker.mjs"),
      file = path.join(dir, "wait.js"),
      image = path.join(dir, "wait.zx");
    freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
    const source = `const view = new Int32Array(new SharedArrayBuffer(4));
      try { Atomics.wait(view, 0, 0, 0); }
      catch (error) { if (error instanceof TypeError) __checks++; }`;
    const program = scriptProgram(
      { source, canBlock: false, includes: [] },
      "let __checks = 0;"
    );
    fs.writeFileSync(
      file,
      `import {print} from "ziran";export function main(){\n${program}\n}`
    );
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", file, "-o", image],
      { cwd: root, env }
    );
    const result = execFileSync(
      process.execPath,
      [worker, image, "--test262-sync", "--test262-isolated"],
      { cwd: root, env, encoding: "utf8", timeout: 30000 }
    );
    assert.equal(result, "1\n");
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("browser promises use guest identity and leave arbitrary return values untouched", () => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "host-promise-"));
  const env = { ...process.env, ZIRAN_ROOT: root };
  try {
    const worker = path.join(dir, "worker.mjs"),
      file = path.join(dir, "identity.js"),
      image = path.join(dir, "identity.zx");
    freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
    fs.writeFileSync(
      file,
      `import { print } from 'ziran';
export async function main(){
  const blob=new Blob(['sample']);
  const p=blob.text();
  print(p!==blob.text(),Object.getPrototypeOf(p)===Promise.prototype,Promise.resolve(p)===p,await p.then(s=>s+'!'));
  const failed=new OfflineAudioContext(1,128,8192).resume();
  print(failed instanceof Promise,await failed.then(()=>false,error=>error.name));
  let hits=0;
  const trap=new Proxy({},{getPrototypeOf(){ hits++;return null; }});
  const thenable={get then(){ hits++;return undefined; }};
  const fake=Object.create(Promise.prototype);
  function identity(value){return value;}
  print(identity(trap)===trap,identity(thenable)===thenable,identity(fake)===fake,hits);
}`
    );
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", file, "-o", image],
      { cwd: root, env }
    );
    const expected =
      "true true true sample!\ntrue InvalidStateError\ntrue true true 0\n";
    for (const [program, args] of [
      [path.join(root, "build/ziran-run"), [image]],
      [process.execPath, [worker, image]]
    ] as const) {
      assert.equal(
        execFileSync(program, args, {
          cwd: root,
          env,
          encoding: "utf8",
          timeout: 30000
        }),
        expected
      );
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test("array searches observe inherited indices without probing the prototype chain", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "array-prototype-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const worker = path.join(dir, "page.mjs");
  const file = path.join(dir, "search.js");
  const image = path.join(dir, "search.zx");
  const body = `
    const calls = [];
    const values = [1, 2, 3];
    const parent = Object.create(Array.prototype);
    parent[1] = NaN;
    Object.setPrototypeOf(values, new Proxy(parent, {
      getPrototypeOf() { throw Error("unexpected prototype walk"); },
      has(target, key) { calls.push("has" + key); return key in target; },
      get(target, key) { calls.push("get" + key); return target[key]; }
    }));
    const start = { valueOf() { values.length = 0; return 0; } };
    print(Array.prototype.indexOf.call(values, undefined, start), calls.join(","));
    values.length = 3;
    calls.length = 0;
    print(Array.prototype.lastIndexOf.call(values, NaN), calls.join(","));
    calls.length = 0;
    print(Array.prototype.includes.call(values, NaN), calls.join(","));
    calls.length = 0;
    print(Array.prototype.includes.call(values, undefined), calls.join(","));
  `;
  const expected =
    "-1 has0,has1,get1,has2\n-1 has2,has1,get1,has0\ntrue get0,get1\ntrue get0\n";
  const run = (command: string, args: string[]) =>
    execFileSync(command, args, {
      cwd: root,
      env: { ...process.env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 30000
    });
  assert.equal(
    run(process.execPath, ["-e", `const print = console.log;${body}`]),
    expected
  );
  fs.writeFileSync(
    file,
    `import {print} from "ziran";export function main(){if(globalThis){${body}}}`
  );
  run(path.join(root, "build/ziran-compile"), ["source", file, "-o", image]);
  assert.ok(usesPage(webBindings(decode(fs.readFileSync(image)))));
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
  assert.equal(run(path.join(root, "build/ziran-run"), [image]), expected);
  assert.equal(run(process.execPath, [worker, image]), expected);
});

test("frame timers keep the Wasm engine and receive a browser clock", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "frame-engine-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const source = path.join(dir, "clock.js"),
    image = path.join(dir, "clock.zx");
  const engine = {
    worker: "node",
    module: "engine.mjs",
    wasm: "engine.wasm",
    whole: []
  };
  for (const name of ["requestAnimationFrame", "setTimeout"]) {
    fs.writeFileSync(
      source,
      `import {print} from 'ziran';export function main(){${name}(()=>print('done'));}`
    );
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", source, "-o", image],
      { cwd: root, env: { ...process.env, ZIRAN_ROOT: root } }
    );
    assert.deepEqual(
      webArguments(image, ["page"], engine, true),
      name === "requestAnimationFrame"
        ? ["page", image, "--web-engine", engine.module, engine.wasm]
        : [engine.worker, image, engine.module]
    );
  }
});

test("XMLHttpRequest acquires blobs at send time and cancels obsolete transfers", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "xhr-transfer-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const env = { ...process.env, ZIRAN_ROOT: root };
  const worker = path.join(dir, "worker.mjs"),
    file = path.join(dir, "case.js"),
    image = path.join(dir, "case.zx");
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
  fs.writeFileSync(
    file,
    `import {print} from 'ziran';export async function main(){
    const x = new window.XMLHttpRequest();
    const url = URL.createObjectURL(new Blob(['binary'], {type:'text/plain'}));
    const loaded = new Promise(resolve => x.onloadend = () => resolve());
    x.open('GET', url);
    x.responseType = 'blob';
    x.overrideMimeType('text/html');
    x.send();
    URL.revokeObjectURL(url);
    await loaded;
    print(x.status, x.response.type, x.getResponseHeader('content-type'), await x.response.text());
    const y = new window.XMLHttpRequest();
    const done = new Promise(resolve => y.onloadend = () => resolve());
    y.onprogress = e => print(e.lengthComputable, e.loaded, e.total);
    y.open('GET', 'data:,obsolete');
    y.send();
    y.open('GET', 'data:text/plain;base64,SGVsbG8=#discard');
    try { y.setRequestHeader('λ', 'test'); } catch (e) { print(e.name); }
    y.send();
    await done;
    print(y.responseText, y.responseURL, y.getResponseHeader('content-length'));
    const z = new window.XMLHttpRequest();
    const aborted = new Promise(resolve => z.onloadend = () => resolve());
    z.onreadystatechange = () => { if (z.readyState === 2) z.abort(); };
    z.onabort = () => print('abort', z.readyState);
    z.onload = () => print('unexpected load');
    z.open('GET', 'data:,canceled');
    z.send();
    await aborted;
    print(z.status, z.readyState);
  }`
  );
  execFileSync(path.join(root, "build/ziran-compile"), ["source", file, "-o", image], {
    cwd: root,
    env
  });
  const expected =
    "200 text/html text/plain binary\nTypeError\ntrue 5 5\nHello data:text/plain;base64,SGVsbG8= null\nabort 4\n0 0\n";
  for (const [program, args] of [
    [path.join(root, "build/ziran-run"), [image]],
    [process.execPath, [worker, image]]
  ] as const) {
    assert.equal(
      execFileSync(program, args, { cwd: root, env, encoding: "utf8", timeout: 30000 }),
      expected
    );
  }
});

test("native pages keep callbacks from successive inline scripts", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "native-inline-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const build = path.join(root, "build");
  const env = { ...process.env, ZIRAN_ROOT: root, BUILD_DIR: build };
  const run = (file: string, args: string[]) =>
    execFileSync(file, args, { cwd: root, env, encoding: "utf8", timeout: 120000 });
  const compiler = path.join(build, "ziran-compile");
  const file = path.join(dir, "callbacks.js"),
    image = path.join(dir, "callbacks.zx");
  fs.writeFileSync(
    file,
    `import { print } from "ziran";
     const suffix = "caller";
     export function main() {
       const body = document.body;
       for (const id of ["one", "two"]) {
         const script = document.createElement("script");
         script.text = "document.addEventListener('probe', () => document.body.id += '-" + id + "');";
         body.appendChild(script);
       }
       body.id = "parent";
       document.dispatchEvent(new Event("probe"));
       print(body.id, suffix);
     }`
  );
  run(compiler, ["source", file, "-o", image]);
  const include = path.join(root, "src");
  const runtime = freezeNativeRuntime(root, dir, run, include, [
    "modules/host/services.c"
  ])();
  fs.symlinkSync(path.join(build, "zx-html.so"), path.join(dir, "zx-html.so"));
  const link = nativeLinker(dir, run, compiler, include, runtime, undefined, [], true);
  assert.equal(run(link(image), []), "parent-one-two caller\n");
});

test("callable carriers expose fixed descriptors and reject false claims on backed objects", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "fixed-descriptor-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const worker = path.join(dir, "page.mjs"),
    file = path.join(dir, "fixed.js"),
    image = path.join(dir, "fixed.zx");
  const run = (command: string, args: string[]) =>
    execFileSync(command, args, {
      cwd: root,
      env: { ...process.env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 30000
    });
  const body = `
    const d = Object.getOwnPropertyDescriptor(RegExp, "prototype");
    print(d.value === RegExp.prototype, d.configurable, d.enumerable, d.writable);
    Object.defineProperty(RegExp,"fixed",{value:17,configurable:false,writable:true});
    Object.defineProperty(RegExp,"fixed",{writable:false});
    print(RegExp.fixed, Reflect.defineProperty(RegExp,"fixed",{value:18}));
    const target = {};
    const invalid = new Proxy(target, {getOwnPropertyDescriptor(){ return {value:42,configurable:false}; }});
    try { Object.getOwnPropertyDescriptor(invalid,"absent"); throw Error("accepted a false descriptor"); }
    catch(error) { print(error instanceof TypeError, Object.hasOwn(target,"absent")); }
  `;
  const expected = "true false false false\n17 false\ntrue false\n";
  assert.equal(
    run(process.execPath, ["-e", `const print=console.log;${body}`]),
    expected
  );
  fs.writeFileSync(
    file,
    `import {print} from "ziran";export function main(){if(globalThis){${body}}}`
  );
  run(path.join(root, "build/ziran-compile"), ["source", file, "-o", image]);
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
  assert.equal(run(path.join(root, "build/ziran-run"), [image]), expected);
  assert.equal(run(process.execPath, [worker, image]), expected);
});

test("secure library windows use isolated storage without enabling shared memory", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "secure-window-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const probes = new Probes();
  probes.rejections = [];
  probes.programs = [];
  for (const id of ["ordinary", "first", "second"]) {
    const secureContext = id !== "ordinary";
    probes.programs.push({
      id,
      feature: `library/${id}`,
      browser: true,
      secureContext,
      source: `export function main(){print(window.isSecureContext,window.crossOriginIsolated);${secureContext ? 'print(window.localStorage.getItem("probe")===null);window.localStorage.setItem("probe","written");' : ""}}`,
      expected: secureContext ? "true false\ntrue" : "false false"
    });
  }
  const version = JSON.parse(
    fs.readFileSync(
      path.join(root, "node_modules/typescript-reference/package.json"),
      "utf8"
    )
  ).version;
  const env = { ...process.env, ZIRAN_ROOT: root };
  const library = prepareLibrary(
    path.join(dir, "api"),
    env,
    process.execPath,
    version,
    probes
  );
  const worker = path.join(dir, "portable.mjs");
  freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker, true);
  for (const p of probes.programs) {
    const image = path.join(dir, p.id + ".zx");
    execFileSync(
      path.join(root, "build/ziran-compile"),
      ["source", path.join(library.sources, p.id + ".js"), "-o", image],
      { cwd: root, env }
    );
    assert.equal(
      execFileSync(
        process.execPath,
        [worker, image, ...(p.secureContext ? ["--secure-window"] : [])],
        { cwd: root, env, encoding: "utf8", timeout: 30000 }
      ),
      p.expected + "\n"
    );
  }
  probes.programs[1].browser = false;
  assert.throws(
    () =>
      prepareLibrary(path.join(dir, "invalid"), env, process.execPath, version, probes),
    /requires a browser/
  );
});

test("a shared worker message can wake a blocked sender and terminate during wait", (t) => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "worker-wait-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const build = path.join(root, "build");
  const env = { ...process.env, ZIRAN_ROOT: root, BUILD_DIR: build };
  const file = path.join(dir, "agent.web.js"),
    image = path.join(dir, "agent.zx");
  fs.writeFileSync(
    file,
    `const source = \`onmessage = function(event) {
       const state = new Int32Array(event.data);
       const start = performance.now();
       Atomics.store(state, 0, 1);
       Atomics.notify(state, 0);
       postMessage(performance.now() >= start);
       Atomics.wait(state, 1, 0);
     };\`;
     const url = URL.createObjectURL(new Blob([source], {type:'text/javascript'}));
     const worker = new Worker(url);
     const data = new Int32Array(new SharedArrayBuffer(8));
     worker.onmessage = event => { console.log(event.data); worker.terminate(); };
     worker.postMessage(data.buffer);
     Atomics.wait(data, 0, 0, 2000);
     console.log(Atomics.load(data, 0));
     URL.revokeObjectURL(url);`
  );
  const run = (name: string, args: string[]) =>
    execFileSync(path.join(build, name), args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 10000
    });
  run("ziran-compile", ["source", file, "-o", image]);
  assert.equal(run("ziran-run", [image]), "1\ntrue\n");
});
