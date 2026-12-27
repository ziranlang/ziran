import { spawn } from "node:child_process";
import { createServer } from "node:http";
import { readFile, mkdir, mkdtemp, rm } from "node:fs/promises";
import { join, extname, resolve } from "node:path";
import { homedir } from "node:os";
import assert from "node:assert/strict";
import { pathToFileURL } from "node:url";

// Serve complete compiler outputs, including website _zx/ script assets.
export async function runBrowser(root, name, validation, expectedStderr = []) {
  assert.match(name, /^[a-z]+$/);
  // Chromium's singleton socket must fit the Unix-domain path limit, even
  // when the caller puts its build artifacts under a deep temporary path.
  const cache = join(homedir(), ".cache");
  await mkdir(cache, { recursive: true });
  const profile = await mkdtemp(join(cache, "zx-web-"));
  const types = {
    ".html": "text/html",
    ".js": "text/javascript",
    ".mjs": "text/javascript",
    ".wasm": "application/wasm",
    ".zx": "application/octet-stream"
  };
  const server = createServer(async (req, res) => {
    try {
      if (req.url === "/favicon.ico") {
        res.writeHead(204).end();
        return;
      }
      if (!req.url.startsWith("/") || req.url.includes("..")) {
        res.writeHead(404).end();
        return;
      }
      const data = await readFile(join(root, name, req.url.slice(1)));
      res.setHeader(
        "Content-Type",
        types[extname(req.url)] || "application/octet-stream"
      );
      res.end(data);
    } catch {
      res.writeHead(404).end();
    }
  });
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const env = { ...process.env, TMPDIR: profile, HARMONY_DESKTOP_RECOVERY: "0" };
  for (const key of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[key];
  }
  const chrome = spawn(
    process.env.CHROMIUM || "chromium",
    [
      "--headless",
      "--no-sandbox",
      "--disable-dev-shm-usage",
      "--remote-debugging-port=0",
      "--user-data-dir=" + profile,
      "about:blank"
    ],
    { env, stdio: ["ignore", "ignore", "pipe"] }
  );
  // A signal exit leaves exitCode null. Observe close before Chrome can exit
  // so a failed launch never strands this test waiting for a second exit.
  const closed = new Promise((resolve) => chrome.once("close", resolve));
  let stderr = "",
    ws;
  try {
    // Chromium may take as long to start as to navigate on a busy runner.
    // Capture the complete line before further diagnostics evict it.
    const endpoint = await new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        reject(Error("Chromium debugger not available: " + stderr));
      }, 60000);
      chrome.once("error", (error) => {
        clearTimeout(timer);
        reject(error);
      });
      closed.then(() => {
        clearTimeout(timer);
        reject(
          Error(`Chromium exited (${chrome.signalCode ?? chrome.exitCode}): ${stderr}`)
        );
      });
      chrome.stderr.on("data", (chunk) => {
        const output = stderr + chunk;
        stderr = output.slice(-12000);
        const url = output.match(/DevTools listening on (ws:\/\/\S+)\s/)?.[1];
        if (url) {
          clearTimeout(timer);
          resolve(url);
        }
      });
    });
    ws = new WebSocket(endpoint);
    await new Promise((resolve, reject) => {
      ws.addEventListener("open", resolve, { once: true });
      ws.addEventListener("error", reject, { once: true });
    });
    let next = 0,
      session;
    const pending = new Map(),
      lines = [],
      diagnostics = [],
      errors = [];
    ws.addEventListener("message", ({ data }) => {
      const message = JSON.parse(data);
      if (message.id) {
        const entry = pending.get(message.id);
        if (!entry) {
          return;
        }
        pending.delete(message.id);
        clearTimeout(entry.timer);
        message.error
          ? entry.reject(Error(JSON.stringify(message.error)))
          : entry.resolve(message.result);
      } else if (message.sessionId === session) {
        if (message.method === "Debugger.paused") {
          console.error(
            "Browser exception:",
            message.params.data?.description || message.params.reason,
            message.params.callFrames.slice(0, 5).map((frame) => ({
              function: frame.functionName,
              location: frame.location
            }))
          );
          void call("Debugger.resume", {}, session);
        }
        if (message.method === "Runtime.consoleAPICalled") {
          const { type, args } = message.params;
          const text = args
            .map((arg) => String(arg.value ?? arg.description))
            .join(" ");
          if (type === "error") {
            // The guest writes stderr as individual console.error lines. Only
            // accept the next exact reference line. Exceptions always fail.
            if (text === expectedStderr[diagnostics.length]) {
              diagnostics.push(text);
            } else {
              errors.push(text);
            }
          } else if (type === "log") {
            lines.push(text);
          }
        }
        if (message.method === "Runtime.exceptionThrown") {
          errors.push(
            message.params.exceptionDetails.exception?.description ||
              message.params.exceptionDetails.text
          );
        }
      }
    });
    function call(method, params = {}, sessionId) {
      return new Promise((resolve, reject) => {
        const id = ++next;
        const timer = setTimeout(
          () => {
            pending.delete(id);
            reject(Error("CDP timeout " + method));
          },
          method === "Page.navigate" ? 60000 : 15000
        );
        pending.set(id, { resolve, reject, timer });
        ws.send(JSON.stringify({ id, method, params, sessionId }));
      });
    }
    const { targetId } = await call("Target.createTarget", { url: "about:blank" });
    session = (await call("Target.attachToTarget", { targetId, flatten: true }))
      .sessionId;
    await call("Runtime.enable", {}, session);
    await call("Page.enable", {}, session);
    if (process.env.ZIRAN_BROWSER_DIAGNOSTIC) {
      await call("Debugger.enable", {}, session);
      await call("Debugger.setPauseOnExceptions", { state: "all" }, session);
    }
    await call(
      "Page.navigate",
      { url: `http://127.0.0.1:${server.address().port}/client.html` },
      session
    );
    const expected = validation
      ? undefined
      : (await readFile(join(root, name + ".txt"), "utf8")).trimEnd();
    const complete = () =>
      diagnostics.length === expectedStderr.length &&
      (validation
        ? validation.complete(lines.join("\n"))
        : lines.join("\n").length >= expected.length);
    for (let i = 0; i < 600 && !errors.length && !complete(); i++) {
      await new Promise((resolve) => setTimeout(resolve, 50));
    }
    assert.deepEqual(errors, []);
    assert.deepEqual(diagnostics, expectedStderr);
    if (validation) {
      validation.check(lines.join("\n"));
    } else {
      assert.equal(lines.join("\n").trimEnd(), expected);
    }
    const version = await call("Browser.getVersion");
    console.log("PASS headless Chromium " + name + ": " + version.product);
    await call("Target.closeTarget", { targetId });
  } finally {
    if (ws) {
      ws.close();
    }
    if (chrome.pid && chrome.exitCode === null && chrome.signalCode === null) {
      chrome.kill("SIGTERM");
    }
    await closed;
    await new Promise((resolve) => server.close(resolve));
    await rm(profile, { recursive: true, force: true, maxRetries: 5 });
  }
}

if (
  process.argv[1] &&
  import.meta.url === pathToFileURL(resolve(process.argv[1])).href
) {
  const expectedStderr = [];
  if (process.argv[4] === "--stderr") {
    const text = await readFile(process.argv[5], "utf8");
    // pageErrors() flushes a final unterminated line and preserves empty lines.
    if (text) {
      expectedStderr.push(...text.replace(/\n$/, "").split("\n"));
    }
  }
  await runBrowser(process.argv[2], process.argv[3], undefined, expectedStderr);
}
