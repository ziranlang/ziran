// A LÖVE game built with ZIRAN_WEB_WAITS=0 keeps its saves without Asyncify, says when
// the browser refuses them, and stops with a clear error at a call that has to wait.
//
// usage: web_no_waits.mjs [COMPILER [PACKS]]
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { execFileSync } from "node:child_process";
import {
  existsSync,
  mkdirSync,
  mkdtempSync,
  readFileSync,
  readdirSync,
  rmSync,
  writeFileSync
} from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const compiler = path.resolve(
  process.argv[2] ?? path.join(root, "build/ziran-compile")
);
const packs = process.argv[3] && path.resolve(process.argv[3]);
const programs = {
  saves: `
function love.load()
  love.window.setMode(80, 60)
  local fs = love.filesystem
  assert(fs.isReady())
  assert(fs.read("not/here") == nil and fs.isMissing("not/here"))
  local before = fs.read("deep/count")
  assert(fs.createDirectory("deep") and fs.write("deep/count", tostring((before or 0) + 1)))
  local file = assert(fs.newFile("deep/lines", "a"))
  assert(file:write("x") and file:close())
  fs.write("gone", "1")
  assert(fs.remove("gone") and fs.isMissing("gone"))
  print("saved", before or "nothing", #fs.read("deep/lines"), fs.flush())
end
local time = 0
function love.update(dt)
  time = time + dt
  if time > 0.3 then time = -1e9; print("later", love.filesystem.flush()) end
end`,
  sleep: `function love.load() love.timer.sleep(0.01) end`,
  coroutine: `print(coroutine.resume(coroutine.create(function() end)))`
};

const scratch = mkdtempSync(path.join(tmpdir(), "zx-no-waits-"));
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript"
};
types[".wasm"] = "application/wasm";
const server = createServer((request, response) => {
  const file = path.join(scratch, new URL(request.url, "http://x").pathname);
  if (!existsSync(file)) {
    response.writeHead(404).end();
    return;
  }
  const type = types[path.extname(file)] ?? "application/octet-stream";
  response.setHeader("Content-Type", type);
  response.end(readFileSync(file));
});
let browser;
try {
  for (const [name, text] of Object.entries(programs)) {
    const source = path.join(scratch, "source", name);
    mkdirSync(source, { recursive: true });
    writeFileSync(path.join(source, "main.lua"), text);
    const build = (folder) => [
      "build",
      "main.lua",
      "--target",
      "web",
      "-o",
      path.join(folder, "index")
    ];
    const output = path.join(scratch, name);
    const env = { ...process.env, ZIRAN_ROOT: root, ZIRAN_WEB_WAITS: "0" };
    const options = { cwd: source, stdio: ["ignore", "ignore", "inherit"] };
    if (packs) {
      const reference = path.join(scratch, `${name}-reference`);
      execFileSync(compiler, build(reference), {
        ...options,
        env: { ...env, ZIRAN_WEB_ENGINE: "build", ZIRAN_WEB_PREPARE_PROVIDER: packs }
      });
      const trace = path.join(scratch, "trace");
      delete env.ZIRAN_WEB_ENGINE;
      execFileSync(
        "/usr/bin/strace",
        [
          "-f",
          "-qq",
          "-e",
          "trace=execve,execveat,connect",
          "-o",
          trace,
          compiler,
          ...build(output)
        ],
        {
          ...options,
          env: {
            ...env,
            PATH: "",
            ZIRAN_WEB_STOCK: packs,
            XDG_CACHE_HOME: path.join(scratch, "cache"),
            HOME: scratch
          }
        }
      );
      assert.match(readFileSync(trace, "utf8").trim(), /^\d+\s+execve\(.*$/);
      assert.deepEqual(readdirSync(output).sort(), readdirSync(reference).sort());
      for (const file of readdirSync(reference)) {
        const actual = readFileSync(path.join(output, file));
        const expected = readFileSync(path.join(reference, file));
        if (file === "index.js" && expected.includes('integrity:"sha256-')) {
          // The offline loader binds embedded LLVM code to its exact image.
          const digest = createHash("sha256")
            .update(readFileSync(path.join(reference, "index-web.zx")))
            .digest("hex");
          const integrity = `,{integrity:"sha256-${Buffer.from(digest, "hex").toString("base64")}"}`;
          assert(expected.includes(integrity));
          const binding = `import zxCompiled from './index-native-module.mjs';\nzxCompiled.zxImage='${digest}';\n`;
          assert(actual.toString().startsWith(binding));
          // Adding fetch integrity can change esbuild's minified names. Run
          // both loaders below and compare all other files byte for byte.
          continue;
        }
        assert(actual.equals(expected), `${name}: ${file} differs`);
      }
    } else {
      execFileSync(compiler, build(output), { ...options, env });
    }
    const script = readdirSync(path.join(scratch, name)).find((file) =>
      file.endsWith("native-module.mjs")
    );
    const engine = readFileSync(path.join(scratch, name, script), "utf8");
    assert(!engine.includes("Asyncify"), `${name} still has Asyncify`);
  }
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const origin = `http://127.0.0.1:${server.address().port}`;
  browser = await chromium.launch({
    executablePath: process.env.CHROMIUM ?? "/usr/bin/chromium",
    args: ["--no-sandbox", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
  });
  // The lines and errors of a page until one of them contains END.
  const run = async (context, name, end) => {
    const page = await context.newPage();
    const lines = [];
    await new Promise((resolve, reject) => {
      const timer = setTimeout(
        () => reject(Error(`${name} never said ${end}: ${lines.join("; ")}`)),
        20000
      );
      const add = (line) => {
        lines.push(line.trim().replace(/\s+/g, " "));
        if (line.includes(end)) {
          clearTimeout(timer);
          resolve();
        }
      };
      page.on("console", (message) => add(message.text()));
      page.on("pageerror", (error) => add(String(error)));
      page.goto(`${origin}/${name}/index.html`).catch(reject);
    });
    // Leave the database time to finish what the last flush began.
    await page.waitForTimeout(200);
    await page.close();
    return lines;
  };
  for (const suffix of packs ? ["-reference", ""] : [""]) {
    const context = await browser.newContext();
    const first = await run(context, "saves" + suffix, "later");
    assert(first.includes("saved nothing 1 true"), first.join("; "));
    assert(first.includes("later true"), first.join("; "));
    const second = await run(context, "saves" + suffix, "later");
    assert(second.includes("saved 1 2 true"), second.join("; "));

    const refused = await browser.newContext();
    await refused.addInitScript(() => {
      IDBObjectStore.prototype.put = function () {
        throw new DOMException("no room", "QuotaExceededError");
      };
    });
    const full = await run(refused, "saves" + suffix, "later");
    assert(full.includes("later false"), full.join("; "));

    const sleep = await run(context, "sleep" + suffix, "love.timer.sleep has to wait");
    assert(sleep.some((line) => line.includes("ZIRAN_WEB_WAITS=0")));
    await run(
      context,
      "coroutine" + suffix,
      "this web build cannot run coroutines or wait"
    );
    await context.close();
    await refused.close();
  }
  console.log("A web build without waits keeps saves and names the calls that wait");
} finally {
  await browser?.close();
  server.close();
  rmSync(scratch, { recursive: true, force: true });
}
