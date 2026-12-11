import fs from "node:fs";
import path from "node:path";
import http from "node:http";
import { spawn } from "node:child_process";
import type { Readable, Writable } from "node:stream";

// Run the generated page, including its real WebGL and C/Wasm providers.
// Chromium's private debugging pipe needs neither an owner display nor a port.
export async function browser(entry: string, scratch: string, env: NodeJS.ProcessEnv) {
  const directory = path.dirname(entry);
  const done = "ZIRAN_LOVE_COVERAGE_DONE";
  const server = http.createServer((request, response) => {
    const name = new URL(request.url!, "http://localhost").pathname.slice(1);
    if (name !== path.basename(name) || !fs.existsSync(path.join(directory, name))) {
      response.writeHead(404).end();
      return;
    }
    const types: Record<string, string> = {
      ".html": "text/html",
      ".js": "text/javascript",
      ".mjs": "text/javascript",
      ".wasm": "application/wasm"
    };
    response.setHeader(
      "Content-Type",
      types[path.extname(name)] ?? "application/octet-stream"
    );
    if (name === path.basename(entry) + ".js") {
      response.end(
        fs.readFileSync(path.join(directory, name), "utf8") +
          `\nconsole.log(${JSON.stringify(done)});\n`
      );
    } else {
      fs.createReadStream(path.join(directory, name)).pipe(response);
    }
  });
  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
  });
  const address = server.address() as { port: number };
  const chromium = spawn(
    process.env.CHROMIUM ?? "chromium",
    [
      "--headless",
      "--no-sandbox",
      "--disable-dev-shm-usage",
      "--use-gl=angle",
      "--use-angle=swiftshader",
      "--enable-unsafe-swiftshader",
      "--remote-debugging-pipe",
      "--no-startup-window",
      "--window-size=800,600",
      `--user-data-dir=${path.join(scratch, "chromium")}`
    ],
    { env, stdio: ["ignore", "ignore", "pipe", "pipe", "pipe"] }
  );
  // `exit` only observes the browser parent. `close` also waits for inherited
  // pipes, so profile-writing children cannot outlive scratch cleanup.
  const closed = new Promise<void>((resolve) =>
    chromium.once("close", () => resolve())
  );
  const input = chromium.stdio[3] as Writable;
  const output = chromium.stdio[4] as Readable;
  let nextId = 0;
  let pending = "";
  let diagnostics = "";
  let stdout = "";
  let session: string | undefined;
  const calls = new Map<
    number,
    { resolve: (value: any) => void; reject: (error: Error) => void }
  >();
  let finish: () => void;
  let fail: (error: Error) => void;
  const completed = new Promise<void>((resolve, reject) => {
    finish = resolve;
    fail = reject;
  });
  // Attach immediately: a failed launch may reject before navigation starts.
  void completed.catch(() => {});
  const abort = (error: Error) => {
    fail(error);
    for (const call of calls.values()) {
      call.reject(error);
    }
    calls.clear();
  };
  chromium.stderr!.on("data", (chunk) => {
    diagnostics = (diagnostics + chunk).slice(-4000);
  });
  chromium.once("error", abort);
  chromium.once("exit", (code) =>
    abort(Error(`Chromium exited (${code}): ${diagnostics}`))
  );
  input.on("error", abort);
  output.on("data", (chunk) => {
    pending += chunk.toString();
    for (;;) {
      const end = pending.indexOf("\0");
      if (end < 0) {
        break;
      }
      const message = JSON.parse(pending.slice(0, end));
      pending = pending.slice(end + 1);
      if (message.id) {
        const call = calls.get(message.id);
        calls.delete(message.id);
        if (message.error) {
          call?.reject(Error(JSON.stringify(message.error)));
        } else {
          call?.resolve(message.result);
        }
      } else if (message.method === "Runtime.consoleAPICalled") {
        const line = message.params.args
          .map((arg: any) => arg.value ?? arg.description ?? "")
          .join(" ");
        if (line === done) {
          finish();
        } else {
          stdout += line + "\n";
        }
      } else if (message.method === "Runtime.exceptionThrown") {
        const exception = message.params.exceptionDetails;
        abort(Error(exception.exception?.description ?? exception.text));
      }
    }
  });
  function send(
    method: string,
    params: Record<string, unknown> = {},
    sessionId?: string
  ) {
    const id = ++nextId;
    return new Promise<any>((resolve, reject) => {
      calls.set(id, { resolve, reject });
      input.write(JSON.stringify({ id, method, params, sessionId }) + "\0");
    });
  }
  const timeout = setTimeout(
    () =>
      abort(
        Error(
          `LÖVE browser execution timed out: ${stdout.slice(-2000)}\n${diagnostics}`
        )
      ),
    60000
  );
  try {
    const { targetId } = await send("Target.createTarget", { url: "about:blank" });
    session = (await send("Target.attachToTarget", { targetId, flatten: true }))
      .sessionId;
    await send("Runtime.enable", {}, session);
    await send("Page.enable", {}, session);
    await send(
      "Page.navigate",
      { url: `http://127.0.0.1:${address.port}/${path.basename(entry)}.html` },
      session
    );
    await completed;
    return stdout;
  } finally {
    clearTimeout(timeout);
    if (chromium.pid && chromium.exitCode === null && chromium.signalCode === null) {
      // Ask Chromium to finish its profile writes before terminating its host.
      void send("Browser.close").catch(() => {});
      const terminate = setTimeout(() => chromium.kill("SIGTERM"), 3000);
      const kill = setTimeout(() => chromium.kill("SIGKILL"), 6000);
      await closed;
      clearTimeout(terminate);
      clearTimeout(kill);
    } else {
      await closed;
    }
    server.closeAllConnections();
    await new Promise<void>((resolve) => server.close(() => resolve()));
  }
}
