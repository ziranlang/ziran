// Compare Requests itself against pinned CPython on a real loopback server.
// Run: node tests/coverage/requests/adapter.mjs [scratch directory]
import assert from "node:assert/strict";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { execFile, execFileSync } from "node:child_process";
import { promisify } from "node:util";
import { createHash } from "node:crypto";
import { buildSync } from "esbuild";
import { chromium } from "playwright-core";
import { buildNatives } from "../../../tools/web/natives.ts";
import { readerSetup } from "../../../src/zx/reader.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const scratch =
  process.argv[2] ?? fs.mkdtempSync(path.join(os.tmpdir(), "ziran-requests-adapter-"));
fs.mkdirSync(scratch, { recursive: true });
const run = promisify(execFile);
const sockets = new Set();
const timers = new Set();
const counts = new Map();
const server = http.createServer(async (request, response) => {
  const url = new URL(request.url, "http://127.0.0.1");
  if (url.pathname === "/") {
    response.end("<!doctype html><title>Requests adapter verification</title>");
    return;
  }
  if (url.pathname === "/probe.zx" || url.pathname === "/error.zx") {
    response.end(fs.readFileSync(path.join(scratch, path.basename(url.pathname))));
    return;
  }
  counts.set(request.url, (counts.get(request.url) ?? 0) + 1);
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
  const body = Buffer.concat(chunks);
  response.setHeader("X-Reply", "present");
  if (url.pathname === "/echo") {
    response.setHeader("Content-Type", "application/octet-stream");
    response.end(body);
  } else if (url.pathname === "/latin1") {
    response.setHeader("Content-Type", "text/plain; charset=iso-8859-1");
    response.end(Buffer.from([99, 97, 102, 233, 0, 255]));
  } else if (url.pathname === "/json") {
    response.setHeader("Content-Type", "application/json");
    response.end(
      JSON.stringify({
        $type: "payload",
        value: { items: [null, { constructor: "kept", __len__: 7 }] }
      })
    );
  } else if (url.pathname === "/multipart") {
    const contentType = request.headers["content-type"] ?? "";
    const boundary = /boundary=([^;]+)/.exec(contentType)?.[1];
    assert.ok(boundary, "multipart boundary on the wire");
    // Preserve every byte except the random boundary chosen by upstream.
    const wire = Buffer.from(
      body.toString("latin1").split(boundary).join("BOUNDARY"),
      "latin1"
    );
    response.setHeader("Content-Type", "application/json");
    response.end(
      JSON.stringify({
        wire: wire.toString("hex"),
        contentType: contentType.replace(boundary, "BOUNDARY")
      })
    );
  } else {
    response.statusCode = 404;
    response.end("missing");
  }
});
server.on("connection", (socket) => {
  sockets.add(socket);
  socket.on("close", () => sockets.delete(socket));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const base = `http://127.0.0.1:${server.address().port}`;
let browser;
const decodeLines = (text) =>
  text
    .trim()
    .split("\n")
    .filter(Boolean)
    .map((line) => JSON.parse(line));
try {
  const source = fs
    .readFileSync(path.join(root, "tests/coverage/requests/adapter.py"), "utf8")
    .replace("@BASE@", base);
  fs.writeFileSync(path.join(scratch, "probe.py"), source);
  const version = await run(
    "python3",
    ["-c", "import requests; print(requests.__version__)"],
    { cwd: root }
  );
  assert.equal(version.stdout.trim(), "2.32.3");
  const reference = await run("python3", [path.join(scratch, "probe.py")], {
    cwd: scratch,
    timeout: 15000
  });
  const expected = decodeLines(reference.stdout);
  assert.equal(expected.length, 6);
  assert.deepEqual(expected[0], [200, [0, 128, 255, 13, 10, 233], "present"]);
  assert.deepEqual(expected[4], [404, false, true]);
  assert.deepEqual(expected[5], ["Timeout"]);
  execFileSync(
    path.join(root, "ziran"),
    ["build", path.join(scratch, "probe.py"), "-o", path.join(scratch, "probe.zx")],
    { cwd: root, stdio: "inherit" }
  );
  const native = await run(
    path.join(root, "ziran"),
    ["run", path.join(scratch, "probe.zx")],
    { cwd: root, timeout: 15000 }
  );
  assert.deepEqual(
    decodeLines(native.stdout),
    expected,
    "Linux ZX Requests matches CPython"
  );
  const imageHash = createHash("sha256")
    .update(fs.readFileSync(path.join(scratch, "probe.zx")))
    .digest("hex");
  fs.writeFileSync(
    path.join(scratch, "error.ts"),
    'throw new Error("native bridge diagnostic");\n'
  );
  execFileSync(
    path.join(root, "ziran"),
    ["build", path.join(scratch, "error.ts"), "-o", path.join(scratch, "error.zx")],
    { cwd: root, stdio: "inherit" }
  );
  buildNatives(root, scratch, {
    initializers: ["zx_http_web_register"],
    sources: ["protocol.c", "web.c"].map((name) =>
      path.join(root, "modules/http", name)
    ),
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
      import {Runtime} from './src/platform/web/runtime.ts';
      import {decode} from './src/zx/format.ts';
      import {prepareNatives} from './src/platform/web/native.ts';
      import factory from ${JSON.stringify(path.join(scratch, "native-module.mjs"))};
      import wasmBinary from ${JSON.stringify(path.join(scratch, "native-module.wasm"))};
      window.fetchCounts={};
      const realFetch=window.fetch;
      window.fetch=(...args)=>{
        const url=new URL(String(args[0]),location.href);
        if(url.search==='?adapter')window.fetchCounts[url.pathname]=(window.fetchCounts[url.pathname]??0)+1;
        return realFetch(...args);
      };
      window.runRequests=async (executor,diagnostic=false)=>{
        const bytes=new Uint8Array(await(await fetch(diagnostic?'/error.zx':'/probe.zx')).arrayBuffer());
        const lines=[];
        let natives;
        const runtime=new Runtime(decode(bytes),{write:(s,kind)=>lines.push(kind==='line'?s+'\\n':s),callService:(n,r)=>natives.service(n,r)});
        const cExecutor=executor==='C/Wasm';
        natives=await prepareNatives(options=>factory({...options,wasmBinary}),()=>runtime,cExecutor?bytes:undefined);
        runtime.native=natives.native;
        try{
          if(executor==='compiled JavaScript')await runtime.prepare();
          await(cExecutor?natives.start():runtime.start());
          return {output:lines.join(''),compiledFunctions:Object.keys(runtime.compiled??{}).length};
        }catch(error){
          return {output:lines.join(''),error:String(error),stack:error.stack,compiledFunctions:Object.keys(runtime.compiled??{}).length};
        }finally{natives.dispose();}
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
  const observations = [];
  for (const executor of ["JavaScript", "compiled JavaScript", "C/Wasm"]) {
    const result = await page.evaluate((mode) => window.runRequests(mode), executor);
    observations.push({ executor, ...result });
    fs.writeFileSync(
      path.join(scratch, "observations.json"),
      JSON.stringify(
        { expected, observations, requests: Object.fromEntries(counts) },
        null,
        2
      ) + "\n"
    );
    assert.equal(result.error, undefined, `${executor}: ${JSON.stringify(result)}`);
    assert.deepEqual(
      decodeLines(result.output),
      expected,
      `${executor} Requests matches CPython`
    );
    assert.equal(result.compiledFunctions > 0, executor === "compiled JavaScript");
    const diagnostic = await page.evaluate(
      (mode) => window.runRequests(mode, true),
      executor
    );
    assert.match(diagnostic.error, /native bridge diagnostic/);
    result.diagnostic = diagnostic.error;
  }
  const fetches = await page.evaluate(() => window.fetchCounts);
  for (const route of ["echo", "latin1", "json", "multipart", "missing", "slow"]) {
    assert.equal(fetches[`/${route}`], 3, `one Fetch per browser executor: ${route}`);
    assert.equal(
      counts.get(`/${route}?adapter`),
      5,
      `one request per runner: ${route}`
    );
  }
  assert.deepEqual(errors, []);
  fs.writeFileSync(
    path.join(scratch, "results.json"),
    JSON.stringify(
      {
        imageHash,
        reference: reference.stdout,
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
    `PASS Requests real transport: Linux ZX and Chromium JavaScript/compiled JavaScript/C-Wasm match pinned CPython; image ${imageHash}`
  );
} finally {
  await browser?.close();
  for (const timer of timers) {
    clearTimeout(timer);
  }
  for (const socket of sockets) {
    socket.destroy();
  }
  await new Promise((resolve) => server.close(resolve));
}
