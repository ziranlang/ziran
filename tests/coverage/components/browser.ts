import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { once } from "node:events";
import fs from "node:fs";
import { createServer } from "node:http";
import path from "node:path";
import { chromium, type Page } from "playwright-core";
import { compilerBuild } from "../compiler.ts";

export const root = path.resolve(import.meta.dirname, "../../..");
export const target = "http://127.0.0.1/";

export function verifyReference(reference: {
  suite: string;
  sources: { name: string; sha256: string; version: string }[];
}) {
  for (const source of reference.sources) {
    const [name, entry] = source.name.split(" ");
    assert.ok(["react", "react-dom", "@mui/material", "@mui/x-charts"].includes(name));
    const installed = path.join(root, "node_modules", name);
    const bytes = fs.readFileSync(path.join(installed, entry));
    assert.equal(createHash("sha256").update(bytes).digest("hex"), source.sha256);
    assert.equal(
      JSON.parse(fs.readFileSync(path.join(installed, "package.json"), "utf8")).version,
      source.version
    );
  }
}

export async function launchBrowser(env: NodeJS.ProcessEnv) {
  // The shared runner removes all display variables. Only opt in to a headed
  // browser when explicitly launched inside tools/private-display.
  const headed = process.env.ZIRAN_COVERAGE_XVFB === "1";
  const clean = { ...env, HARMONY_DESKTOP_RECOVERY: "0" } as NodeJS.ProcessEnv;
  for (const key of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete clean[key];
  }
  if (headed) {
    const { DISPLAY, XAUTHORITY } = process.env;
    assert(
      DISPLAY && /^:[1-9]\d*$/.test(DISPLAY) && XAUTHORITY?.includes("/xvfb-run."),
      "Run headed coverage inside tools/private-display"
    );
    Object.assign(clean, { DISPLAY, XAUTHORITY });
  }
  // Keep the task's scratch directory but shorten the Unix socket name.
  const fd =
    process.platform === "linux" && clean.TMPDIR && Buffer.byteLength(clean.TMPDIR) > 55
      ? fs.openSync(clean.TMPDIR, "r")
      : undefined;
  if (fd !== undefined) {
    clean.TMPDIR = `/proc/${process.pid}/fd/${fd}`;
  }
  try {
    const browser = await chromium.launch({
      executablePath:
        env.CHROMIUM ??
        execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
      headless: !headed,
      env: clean,
      args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    });
    if (fd !== undefined) {
      browser.once("disconnected", () => fs.closeSync(fd));
    }
    return browser;
  } catch (error) {
    if (fd !== undefined) {
      fs.closeSync(fd);
    }
    throw error;
  }
}

export function compileWeb(
  input: string,
  dir: string,
  env: NodeJS.ProcessEnv,
  compiler = path.join(compilerBuild, "ziran-compile")
) {
  execFileSync(
    compiler,
    ["build", input, "--target", "web", "-o", path.join(dir, "view")],
    {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root, BUILD_DIR: compilerBuild },
      stdio: "pipe",
      /* A full emcc web build needs well over 30 s whenever other lanes are
         building alongside; the timeout only bounds the wait, not the test. */
      timeout: 120000
    }
  );
}

export function runNative(
  input: string,
  env: NodeJS.ProcessEnv,
  files: Record<string, string>
) {
  // The driver's run command can rebuild the checkout runner between cases.
  // Execute the compiled image with the runner and providers staged together.
  const image = path.join(path.dirname(input), "probe.zx");
  const options = {
    cwd: root,
    env: { ...env, ZIRAN_ROOT: root, BUILD_DIR: compilerBuild },
    encoding: "utf8" as const,
    stdio: "pipe" as const,
    timeout: 120000
  };
  execFileSync(files.compiler, ["build", input, "-o", image], options);
  return execFileSync(
    files.runner,
    ["--config", files.react_config, image],
    options
  ).replace(/\r?\n$/, "");
}

// A run owns its bundle URLs. Serve just the immutable bytes in this map,
// avoiding a transfer of the entire bundle over the automation pipe on every
// navigation. Only scripts and binaries can be reused between documents.
export async function serveAssets(files: Map<string, Buffer>) {
  const mime = new Map([
    [".js", "text/javascript"],
    [".mjs", "text/javascript"],
    [".html", "text/html; charset=utf-8"],
    [".wasm", "application/wasm"],
    [".zx", "application/octet-stream"]
  ]);
  const server = createServer((request, response) => {
    const name = request.url?.split("?", 1)[0].slice(1) ?? "";
    const body = files.get(name);
    const type = mime.get(path.extname(name));
    if (!body || !type || request.method !== "GET") {
      response.writeHead(404).end();
      return;
    }
    response
      .writeHead(200, {
        "Content-Type": type,
        "Content-Length": body.length,
        "Cache-Control": name.endsWith(".html")
          ? "no-store"
          : "private, max-age=3600, immutable"
      })
      .end(body);
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const address = server.address();
  assert(address && typeof address === "object");
  return { url: `http://127.0.0.1:${address.port}/`, close: () => server.close() };
}

export async function openWeb(page: Page, dir: string) {
  await page.route(target + "**", (route) => {
    const file = path.join(dir, path.basename(new URL(route.request().url()).pathname));
    return fs.existsSync(file) && fs.statSync(file).isFile()
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  await page.goto(target + "view.html");
}

export async function settle(page: Page) {
  await page.evaluate(
    () =>
      new Promise<void>((done) =>
        requestAnimationFrame(() => requestAnimationFrame(() => done()))
      )
  );
}
