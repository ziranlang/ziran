// Opens view-background, hides its tab behind another one and checks that only
// the marked handler runs on, that it skips no phase and that nothing is drawn.
// Playwright reports every tab as shown, so this talks to Chromium directly.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import readline from "node:readline";

const [directory] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const server = http.createServer((request, response) => {
  const file = path.join(directory, path.basename(request.url));
  if (!fs.existsSync(file) || request.url === "/") {
    response.writeHead(204).end();
    return;
  }
  const type = types[path.extname(file)] ?? "application/octet-stream";
  response.writeHead(200, { "Content-Type": type }).end(fs.readFileSync(file));
});
await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
const profile = fs.mkdtempSync(path.join(os.tmpdir(), "background-"));
const browser = spawn(
  process.env.CHROMIUM,
  [
    "--headless=new",
    "--remote-debugging-port=0",
    "--no-first-run",
    "--enable-unsafe-swiftshader",
    `--user-data-dir=${profile}`,
    "about:blank"
  ],
  { stdio: ["ignore", "ignore", "pipe"] }
);
const lines = [];
const failures = [];
const replies = new Map();
let socket;
let calls = 0;

function send(method, params = {}, sessionId = undefined) {
  const id = ++calls;
  socket.send(JSON.stringify({ id, method, params, sessionId }));
  return new Promise((resolve, reject) => replies.set(id, { resolve, reject }));
}

function receive({ data }) {
  const { id, method, params, result, error } = JSON.parse(data);
  if (replies.has(id)) {
    const { resolve, reject } = replies.get(id);
    replies.delete(id);
    error ? reject(Error(error.message)) : resolve(result);
  } else if (method === "Runtime.consoleAPICalled") {
    const text = params.args.map((value) => value.value).join(" ");
    (params.type === "error" ? failures : lines).push(...text.split("\n"));
  } else if (method === "Runtime.exceptionThrown") {
    failures.push(params.exceptionDetails.exception?.description ?? "exception");
  }
}

async function until(done, reason) {
  const deadline = Date.now() + 30000;
  while (!(await done())) {
    assert.deepEqual(failures, []);
    assert(Date.now() < deadline, `${reason}: ${lines.join(" | ")}`);
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
}

try {
  for await (const line of readline.createInterface({ input: browser.stderr })) {
    const address = /^DevTools listening on (.*)$/.exec(line)?.[1];
    if (address) {
      socket = new WebSocket(address);
      break;
    }
  }
  assert(socket, "Chromium did not start");
  browser.stderr.resume();
  await new Promise((resolve, reject) => {
    socket.onopen = resolve;
    socket.onerror = () => reject(Error("cannot connect to Chromium"));
  });
  socket.onmessage = receive;
  const { targetId } = await send("Target.createTarget", { url: "about:blank" });
  const { sessionId } = await send("Target.attachToTarget", {
    targetId,
    flatten: true
  });
  const evaluate = async (expression) =>
    (await send("Runtime.evaluate", { expression, returnByValue: true }, sessionId))
      .result.value;
  const visibility = (state) =>
    until(
      async () => (await evaluate("document.visibilityState")) === state,
      `the tab is not ${state}`
    );
  const draws = () => evaluate("draws");
  const plain = () => lines.some((line) => line.startsWith("plain "));
  const phases = () =>
    lines
      .filter((line) => line.startsWith("phase "))
      .map((line) => Number(line.slice(6)));

  await send("Runtime.enable", {}, sessionId);
  await send("Page.enable", {}, sessionId);
  const source = `
    globalThis.draws = 0;
    for (const name of ["clear", "drawArrays", "drawArraysInstanced", "drawElements"]) {
      const draw = WebGL2RenderingContext.prototype[name];
      WebGL2RenderingContext.prototype[name] = function (...args) {
        draws++;
        return draw.apply(this, args);
      };
    }`;
  await send("Page.addScriptToEvaluateOnNewDocument", { source }, sessionId);
  const url = `http://127.0.0.1:${server.address().port}/index.html`;
  await send("Page.navigate", { url }, sessionId);
  await until(() => phases().length > 0 && plain(), "the page does not run");

  const other = await send("Target.createTarget", { url: "about:blank" });
  await send("Target.activateTarget", { targetId: other.targetId });
  await visibility("hidden");
  await new Promise((resolve) => setTimeout(resolve, 300));
  lines.length = 0;
  const before = await draws();
  await until(() => phases().length >= 4, "the marked handler stopped in a hidden tab");
  const hidden = phases();
  assert.deepEqual(
    hidden,
    hidden.map((_, index) => hidden[0] + index)
  );
  assert(!plain(), "an unmarked handler ran in a hidden tab");
  assert(before > 0, "the page was never drawn");
  assert.equal(await draws(), before, "a hidden tab was drawn");

  await send("Target.activateTarget", { targetId });
  await visibility("visible");
  await until(plain, "the unmarked handler did not come back");
  await until(async () => (await draws()) > before, "the shown tab was not drawn");
  assert.deepEqual(failures, []);
} finally {
  const ended = new Promise((resolve) => browser.once("exit", resolve));
  if (browser.exitCode === null && browser.signalCode === null) {
    // A killed browser leaves its processes writing to the profile.
    if (socket?.readyState === WebSocket.OPEN) {
      socket.send(JSON.stringify({ id: ++calls, method: "Browser.close" }));
    } else {
      browser.kill();
    }
    await ended;
  }
  socket?.close();
  server.close();
  fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
}
