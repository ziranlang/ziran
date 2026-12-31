// Run identical programs in fresh Chromium documents and the native HTML API host.
import assert from "node:assert/strict";
import { execFile, execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { once } from "node:events";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import { promisify } from "node:util";
import { chromium } from "playwright-core";

const root = path.resolve(import.meta.dirname, "../../..");
const inventory = path.join(root, "tests/coverage/html/inventory.json");
const output = process.argv[2];
assert(
  output && !path.resolve(output).startsWith(root + path.sep),
  "Specify an output file outside the checkout"
);
const execute = promisify(execFile);
const command = (name, ...args) =>
  execFileSync(name, args, { cwd: root, encoding: "utf8" }).trim();
const digest = (file) =>
  createHash("sha256").update(fs.readFileSync(file)).digest("hex");

function handlers() {
  const { features } = JSON.parse(fs.readFileSync(inventory, "utf8"));
  return features
    .filter((f) => f.category === "handlers")
    .map(({ id, name }) => {
      const [group, key] = name.split("/");
      assert(["body", "HTML elements"].includes(group) && /^on[a-z]+$/.test(key));
      const type = JSON.stringify(key.slice(2));
      const body = group === "body";
      // The body forwards these setters to Window. Dispatch on the event target,
      // then verify that replacing and clearing the handler take effect.
      return [
        id,
        `const host = ${body ? "document.body" : 'document.createElement("div")'};
      const target = ${body ? "window" : "host"};
      let log = '';
      host.${key} = e => { if(e.type === ${type} && e.target === target) log += 'a'; };
      target.dispatchEvent(new Event(${type}));
      host.${key} = () => { log += 'b'; };
      target.dispatchEvent(new Event(${type}));
      host.${key} = null;
      target.dispatchEvent(new Event(${type}));
      print(log);`
      ];
    });
}

function webCases(origin) {
  const parent = `const p=document.createElement('div'); const el=document.createElement('button'); p.append(el); document.body.append(p);`;
  return Object.entries({
    "dom/move-between-parents": `${parent} document.body.append(el); print(p.childNodes.length+':'+(el.parentNode===document.body));`,
    "dom/live-and-static": `${parent} const live=p.children; const fixed=p.querySelectorAll('button'); el.remove(); print(live.length+':'+fixed.length);`,
    "dom/mutation-records": `${parent} const obs=new MutationObserver(()=>{}); obs.observe(p,{attributes:true,childList:true,subtree:true}); el.setAttribute('title','x'); el.remove(); print(obs.takeRecords().map(r=>r.type).join(','));`,
    "dom/deep-clone": `${parent} el.textContent='original'; const copy=p.cloneNode(true); el.textContent='changed'; print(copy.firstChild.textContent);`,
    "events/capture-and-bubble": `${parent} let s=''; p.addEventListener('click',()=>s+='a',true); el.addEventListener('click',()=>s+='b'); p.addEventListener('click',()=>s+='c'); el.click(); print(s);`,
    "events/cancel-default": `${parent} el.onclick=()=>false; const event=new Event('click',{cancelable:true}); print(el.dispatchEvent(event)+':'+event.defaultPrevented);`,
    "events/once": `${parent} let n=0; el.addEventListener('click',()=>n++,{once:true}); el.click(); el.click(); print(n);`,
    "forms/reset-and-submit": `const form=document.createElement('form'); form.innerHTML='<input name=q value=first><input name=n disabled value=hidden>'; form.firstChild.value='second'; const before=new FormData(form); form.reset(); print(before.get('q')+':'+before.has('n')+':'+form.firstChild.value);`,
    "storage/independent-areas": `localStorage.setItem('k','local'); sessionStorage.setItem('k','session'); localStorage.removeItem('k'); print(String(localStorage.getItem('k'))+':'+sessionStorage.getItem('k'));`,
    "storage/overwrite-and-clear": `localStorage.clear(); localStorage.setItem('q','1'); localStorage.setItem('q','2'); const value=localStorage.length+':'+localStorage.getItem('q'); localStorage.clear(); print(value+':'+localStorage.length);`,
    "fetch/response-and-headers": `fetch('${origin}/data').then(async r=>print(r.status+':'+r.headers.get('x-check')+':'+(await r.json()).n));`,
    "fetch/post-echo": `fetch('${origin}/echo',{method:'POST',body:'probe'}).then(r=>r.text()).then(s=>print(s));`,
    "fetch/http-error": `fetch('${origin}/missing').then(r=>print(r.ok+':'+r.status));`,
    "fetch/abort": `const controller=new AbortController(); controller.abort(); fetch('${origin}/data',{signal:controller.signal}).then(()=>print('resolved'),e=>print(e.name));`,
    "socket/receive-and-close": `const socket=new WebSocket('${origin.replace("http:", "ws:")}/stream'); let value=''; socket.onmessage=e=>{value=e.data;}; socket.onclose=e=>print(value+':'+e.code);`,
    "socket/binary-and-reason": `const socket=new WebSocket('${origin.replace("http:", "ws:")}/binary'); let value='';
    socket.onopen=()=>{value+='open:';};
    socket.onmessage=e=>{if(socket.binaryType==='blob'){value+=e.data.size+':';socket.binaryType='arraybuffer';}else{value+=new Uint8Array(e.data).join(',');}};
    socket.onclose=e=>print(value+':'+e.code+':'+e.reason+':'+e.wasClean);`,
    "worker/message": `const url=URL.createObjectURL(new Blob(['onmessage=e=>postMessage(e.data*2)'],{type:'text/javascript'})); const worker=new Worker(url); worker.onmessage=e=>{print(e.data);worker.terminate();URL.revokeObjectURL(url);};worker.postMessage(21);`,
    "promises/microtask-order": `let log=''; Promise.resolve().then(()=>log+='a').then(()=>log+='c'); queueMicrotask(()=>log+='b'); setTimeout(()=>print(log),0);`,
    "promises/recovery": `let n=0; Promise.reject('x').catch(s=>s+'y').finally(()=>{n++;}).then(s=>print(s+':'+n));`,
    "promises/all-settled": `Promise.allSettled([Promise.resolve(1),Promise.reject(2)]).then(xs=>print(xs.map(x=>x.status).join(',')));`
  });
}

function loopback() {
  const server = http.createServer(async (req, res) => {
    if (req.url === "/echo") {
      let text = "";
      for await (const chunk of req) {
        text += chunk;
      }
      res.end(req.method + ":" + text);
    } else if (req.url === "/data") {
      res.writeHead(200, { "x-check": "yes", "content-type": "application/json" });
      res.end('{"n":42}');
    } else {
      res.writeHead(req.url === "/" ? 200 : 404, { "content-type": "text/html" });
      res.end("<!doctype html><body></body>");
    }
  });
  server.on("upgrade", (req, socket) => {
    socket.on("error", () => socket.destroy());
    socket.setTimeout(4000, () => socket.destroy());
    const key = createHash("sha1")
      .update(req.headers["sec-websocket-key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11")
      .digest("base64");
    socket.write(
      `HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${key}\r\n\r\n`
    );
    if (req.url === "/binary") {
      // Change binaryType between messages. Close with a UTF-8 reason.
      socket.write(
        Buffer.from([0x82, 2, 0, 1, 0x82, 3, 255, 0, 3, 0x88, 4, 3, 232, 0xce, 0xbb])
      );
    } else {
      // A complete text message followed by a normal-close frame (1000).
      socket.write(Buffer.from([0x81, 2, 111, 107, 0x88, 2, 3, 232]));
    }
    socket.once("data", () => socket.end());
  });
  return server;
}

async function run(work, browser, origin) {
  const base = command("git", "rev-parse", "HEAD");
  command("make", "-s", "-j1", "build/ziran-compile", "build/ziran-run");
  const compiler = path.join(work, "ziran-compile");
  const runtime = path.join(work, "ziran-run");
  for (const file of [compiler, runtime]) {
    fs.copyFileSync(path.join(root, "build", path.basename(file)), file);
  }
  const inputs = {
    compiler: digest(compiler),
    runtime: digest(runtime),
    runner: digest(import.meta.filename),
    inventory: digest(inventory)
  };
  const source = path.join(work, "probe.ts");
  async function observe(body) {
    fs.writeFileSync(
      source,
      `import { print } from "ziran";\nexport function main(){\n${body}\n}\n`
    );
    try {
      const { stdout } = await execute(compiler, ["run", source], {
        cwd: work,
        env: { ...process.env, ZIRAN_ROOT: root, ZIRAN_HTML_ADDRESS: origin },
        timeout: 60000
      });
      return { value: stdout.replace(/\r?\n$/, "") };
    } catch (error) {
      if (error.code === "ENOENT") {
        throw error;
      }
      return {
        error: error.killed
          ? "timeout"
          : (error.stderr.trim() || `exit ${error.code ?? error.signal}`)
              .replaceAll(work + "/", "")
              .replaceAll(root + "/", "")
              .replaceAll(origin, "<origin>")
              .slice(0, 350)
      };
    }
  }
  assert.equal((await observe('print("ready");')).value, "ready");
  const suites = [];
  for (const [name, title, scope, cases] of [
    [
      "handlers",
      "HTML event handlers",
      "Dispatch synthetic events through each HTML handler, replace the callback and clear it. Body handlers dispatch on Window. This measures callback delivery, not hardware input.",
      handlers()
    ],
    [
      "web",
      "DOM and Web APIs",
      "Compare mutation, event order, forms, storage, loopback HTTP and WebSocket, workers and promise scheduling in isolated programs.",
      webCases(origin)
    ]
  ]) {
    const results = [];
    for (const [id, body] of cases) {
      const page = await browser.newPage();
      let expected;
      try {
        await page.goto(origin);
        expected = await page.evaluate(
          (code) =>
            new Promise((resolve, reject) => {
              setTimeout(() => reject(Error("Reference returned no value")), 5000);
              new Function("print", '"use strict";\n' + code)((v) =>
                resolve(String(v))
              );
            }),
          body
        );
      } finally {
        await page.close();
      }
      if (name === "handlers" && expected !== "ab") {
        results.push({
          id,
          status: "unresolved",
          detail: "Chromium did not deliver both callbacks for this handler.",
          backends: { native: "unresolved" }
        });
        continue;
      }
      const { value, error } = await observe(body);
      const status = value === expected ? "pass" : "fail";
      results.push({
        id,
        status,
        backends: { native: status },
        detail: `Chromium ${JSON.stringify(expected)} · Ziran ${error ?? JSON.stringify(value)}`
      });
    }
    suites.push({
      name,
      title,
      scope: `${scope} Reference Chromium ${browser.version()}.`,
      results
    });
    console.log(
      title,
      results.filter((x) => x.status === "pass").length,
      "/",
      results.length
    );
  }
  assert.equal(inputs.runner, digest(import.meta.filename));
  assert.equal(inputs.inventory, digest(inventory));
  fs.writeFileSync(
    output,
    JSON.stringify(
      { base, measured: new Date().toISOString(), inputs, suites },
      null,
      2
    ) + "\n"
  );
}

const server = loopback();
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "coverage-web-"));
let browser;
try {
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? command("which", "chromium"),
    headless: true
  });
  await run(scratch, browser, `http://127.0.0.1:${server.address().port}`);
} finally {
  await browser?.close();
  server.close();
  fs.rmSync(scratch, { recursive: true, force: true });
}
