// Real Fetch transport, including host suspension, through both web executors.
// Run with: node tests/coverage/requests/transport.mjs [scratch directory]
import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { execFile, execFileSync } from "node:child_process";
import { promisify } from "node:util";
import { buildSync } from "esbuild";
import { chromium } from "playwright-core";
import { buildNatives } from "../../../tools/web/natives.ts";
import { readerSetup } from "../../../src/zx/reader.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const scratch =
  process.argv[2] ?? fs.mkdtempSync(path.join(os.tmpdir(), "ziran-fetch-"));
fs.mkdirSync(scratch, { recursive: true });
const counts = new Map();
const active = new Set();
const timers = new Set();
const server = http.createServer(async (request, response) => {
  const url = new URL(request.url, "http://127.0.0.1");
  if (url.pathname === "/probe.zx" || url.pathname === "/dispose.zx") {
    response.end(fs.readFileSync(path.join(scratch, path.basename(url.pathname))));
    return;
  }
  if (url.pathname === "/") {
    response.end("<!doctype html><title>HTTP transport verification</title>");
    return;
  }
  const key = url.pathname + url.search;
  counts.set(key, (counts.get(key) ?? 0) + 1);
  if (url.pathname === "/network") {
    request.socket.destroy();
    return;
  }
  if (url.pathname === "/slow") {
    const timer = setTimeout(() => {
      timers.delete(timer);
      response.end("late");
    }, 1500);
    timers.add(timer);
    return;
  }
  const chunks = [];
  for await (const chunk of request) {
    chunks.push(chunk);
  }
  response.writeHead(url.pathname === "/missing" ? 404 : 200, {
    "Content-Type": "application/octet-stream",
    "X-Reply": "present"
  });
  response.end(
    url.pathname === "/echo"
      ? Buffer.concat(chunks)
      : url.pathname === "/size"
        ? Buffer.alloc(64, 97)
        : Buffer.from("café", "utf8")
  );
});
server.on("connection", (socket) => {
  active.add(socket);
  socket.on("close", () => active.delete(socket));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const base = `http://127.0.0.1:${server.address().port}`;
const client = JSON.stringify(path.join(root, "modules/http/text.c"));
const source = `import {print} from 'ziran';
import {executeBinary} from ${client};
function request(route: string, method: 'GET'|'POST', body: number[], maxBytes: number, timeout: number) {
  return executeBinary({url:${JSON.stringify(base)}+route,method,body,
    headers:[{name:"X-Probe",value:"binary"}],maxBytes,timeout});
}
const a=request('/echo?image','POST',[0,128,255,13,10,233],4096,2000);
if(a.state!=='done') throw Error(JSON.stringify(a));
print(JSON.stringify([a.state,a.status,a.bytes,a.headers.some(h=>h.name.toLowerCase()==='x-reply'&&h.value==='present')]));
const b=request('/text?image','GET',[],4096,2000);
print(JSON.stringify(b.state==='done'?[b.status,b.bytes]:b));
const c=request('/missing?image','GET',[],4096,2000);
print(JSON.stringify(c.state==='done'?[c.status,c.bytes]:c));
print(JSON.stringify(request('/size?image','GET',[],8,2000)));
print(JSON.stringify(request('/slow?image','GET',[],4096,80)));
print(JSON.stringify(request('/network?image','GET',[],4096,2000)));
`;
fs.writeFileSync(path.join(scratch, "probe.ts"), source);
fs.writeFileSync(
  path.join(scratch, "dispose.ts"),
  source.slice(0, source.indexOf("const a=")) +
    `print(JSON.stringify(request('/slow?dispose','GET',[],4096,2000)));`
);
fs.writeFileSync(
  path.join(scratch, "tsconfig.json"),
  JSON.stringify({
    compilerOptions: {
      target: "ES2022",
      module: "ESNext",
      moduleResolution: "bundler",
      lib: ["ES2022", "DOM"],
      types: [],
      strict: true,
      noEmit: true
    },
    include: ["probe.ts", "dispose.ts"]
  })
);
let browser;
try {
  execFileSync(
    path.join(root, "ziran"),
    ["build", path.join(scratch, "probe.ts"), "-o", path.join(scratch, "probe.zx")],
    { cwd: root, stdio: "inherit" }
  );
  execFileSync(
    path.join(root, "ziran"),
    ["build", path.join(scratch, "dispose.ts"), "-o", path.join(scratch, "dispose.zx")],
    { cwd: root, stdio: "inherit" }
  );
  const native = await promisify(execFile)(
    path.join(root, "ziran"),
    ["run", path.join(scratch, "probe.zx")],
    { cwd: root, timeout: 15000 }
  );
  const imageHash = execFileSync("sha256sum", [path.join(scratch, "probe.zx")], {
    encoding: "utf8"
  }).split(" ")[0];
  buildNatives(root, scratch, {
    initializers: ["zx_http_web_register", "zx_test_sync_register"],
    sources: [
      ...["protocol.c", "web.c"].map((name) => path.join(root, "modules/http", name)),
      path.join(root, "tests/coverage/requests/sync-service.c")
    ],
    includes: [path.join(root, "modules/http")],
    ports: [],
    features: ["host-suspension"],
    libraries: [path.join(root, "modules/http/web-adapter.js")]
  });
  const bundle = buildSync({
    stdin: {
      resolveDir: root,
      contents:
        readerSetup() +
        `
      import {Runtime,settle} from './src/platform/web/runtime.ts';
      import {decode} from './src/zx/format.ts';
      import {prepareNatives} from './src/platform/web/native.ts';
      import factory from ${JSON.stringify(path.join(scratch, "native-module.mjs"))};
      import wasmBinary from ${JSON.stringify(path.join(scratch, "native-module.wasm"))};
      window.fetchCounts = {};
      const realFetch = window.fetch;
      window.fetch = (...args) => {
        const url = new URL(String(args[0]), location.href);
        if(!url.pathname.endsWith('.zx')) {
          const key = url.pathname+url.search;
          window.fetchCounts[key]=(window.fetchCounts[key]??0)+1;
        }
        return realFetch(...args);
      };
      window.runTransport = async (executor, dispose) => {
        const cExecutor=executor==='C/Wasm';
        const bytes=new Uint8Array(await (await fetch(dispose?'/dispose.zx':'/probe.zx')).arrayBuffer());
        const lines=[];
        let natives;
        const runtime=new Runtime(decode(bytes),{write:(s,kind)=>lines.push(kind==='line'?s+'\\n':s),callService:(n,r)=>natives.service(n,r)});
        natives=await prepareNatives(options=>factory({...options,wasmBinary}),()=>runtime,cExecutor?bytes:undefined);
        runtime.native=natives.native;
        const sync=natives.service('test-sync','héllo\\u0000world');
        if(typeof sync!=='string'||sync!=='héllo\\u0000world') throw Error('synchronous service ABI changed');
        if(executor==='compiled JavaScript') await runtime.prepare();
        if(dispose) {
          const resumed=cExecutor?natives.start():runtime.start();
          setTimeout(()=>natives.dispose(),30);
          try { await resumed; return 'unexpected success'; }
          catch(e) { await new Promise(r=>setTimeout(r,100)); return String(e); }
        }
        try {
          await (cExecutor?natives.start():runtime.start());
          const call=async request=>{
            const reply=natives.service('http',JSON.stringify(request));
            return JSON.parse(await (cExecutor?reply:settle(runtime.schedule(runtime.resumeHost(reply)))));
          };
          const opened=await call({op:'start',url:location.origin+'/slow?cancel',method:'GET',body:'',headers:[],timeout:2000,maxBytes:4096});
          await new Promise(r=>setTimeout(r,30));
          const cancelled=await call({op:'cancel',id:opened.id});
          const unknown=await call({op:'poll',id:opened.id});
          return {lines,cancelled,unknown,compiledFunctions:Object.keys(runtime.compiled??{}).length};
        } finally { natives.dispose(); }
      };
    `
    },
    loader: { ".wasm": "binary" },
    bundle: true,
    write: false,
    target: "es2022",
    format: "esm",
    platform: "browser",
    external: ["node:*"]
  }).outputFiles[0].text;
  browser = await chromium.launch({
    headless: true,
    executablePath:
      process.env.CHROMIUM ??
      execFileSync("which", ["chromium"], { encoding: "utf8" }).trim()
  });
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(String(error)));
  await page.goto(base);
  await page.addScriptTag({ content: bundle, type: "module" });
  const expected = [
    ["done", 200, [0, 128, 255, 13, 10, 233], true],
    [200, [99, 97, 102, 195, 169]],
    [404, [99, 97, 102, 195, 169]],
    { state: "error", error: "size" },
    { state: "error", error: "timeout" },
    { state: "error", error: "network" }
  ];
  const observations = [];
  assert.deepEqual(
    native.stdout
      .trim()
      .split("\n")
      .map((line) => JSON.parse(line)),
    expected
  );
  for (const executor of ["JavaScript", "compiled JavaScript", "C/Wasm"]) {
    const result = await page.evaluate((c) => window.runTransport(c, false), executor);
    const decoded = result.lines
      .join("")
      .trim()
      .split("\n")
      .filter(Boolean)
      .map((line) => JSON.parse(line));
    assert.deepEqual(decoded, expected);
    assert.deepEqual(result.cancelled, { state: "cancelled" });
    assert.deepEqual(result.unknown, { state: "error", error: "unknown" });
    assert.equal(result.compiledFunctions > 0, executor === "compiled JavaScript");
    const disposed = await page.evaluate((c) => window.runTransport(c, true), executor);
    assert.match(disposed, /runtime is closed/);
    observations.push({
      executor,
      ...result,
      disposed
    });
  }
  const fetches = await page.evaluate(() => window.fetchCounts);
  for (const route of [
    "/echo?image",
    "/text?image",
    "/missing?image",
    "/size?image",
    "/slow?image",
    "/slow?cancel",
    "/slow?dispose",
    "/network?image"
  ]) {
    assert.equal(fetches[route], 3, `one Fetch per executor: ${route}`);
    if (!route.startsWith("/network")) {
      assert.equal(
        counts.get(route),
        route.includes("?image") ? 4 : 3,
        `server receives each request once: ${route}`
      );
    }
  }
  // Chromium may retry an interrupted connection internally. It must never
  // replay a successfully received HTTP response or a timed out request.
  assert.ok(counts.get("/network?image") >= 4);
  assert.deepEqual(errors, []);
  fs.writeFileSync(
    path.join(scratch, "results.json"),
    JSON.stringify(
      {
        imageHash,
        native: native.stdout,
        observations,
        fetches,
        requests: Object.fromEntries(counts),
        errors
      },
      null,
      2
    ) + "\n"
  );
  console.log(
    `PASS HTTP transport: both web executors, binary body/headers, status, size, timeout, network failure, cancel, disposal; image ${imageHash}`
  );
} finally {
  await browser?.close();
  for (const timer of timers) {
    clearTimeout(timer);
  }
  for (const socket of active) {
    socket.destroy();
  }
  await new Promise((resolve) => server.close(resolve));
}
