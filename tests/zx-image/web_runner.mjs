// A standalone picker selects its guest at run time, including view images.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { chromium } from "playwright-core";

const compiler = path.resolve("build/ziran-compile");
const assets = process.argv.includes("--assets");
const custom = process.argv[2] === "--services";
const work = fs.mkdtempSync(path.join(os.tmpdir(), "zx-web-runner-"));
const packs = custom ? path.join(work, "packs") : path.resolve(process.argv[2]);
const source = path.join(work, "app.tsx");
const env = {
  ZIRAN_ROOT: process.cwd(),
  HOME: work,
  PATH: "",
  ZIRAN_WEB_STOCK: packs,
  ZIRAN_WEB_RUNNER: "1"
};
const args = ["build", source, "--target", "web", "-o"];
const trace = path.join(work, "trace");
const output = path.join(work, "page");
const reference = path.join(work, "reference");
try {
  const data = path.join(work, "assets");
  const item = path.join(data, "value.txt");
  if (assets) {
    fs.mkdirSync(data);
    fs.writeFileSync(item, "first file");
    env.ZIRAN_WEB_ASSETS = data;
  }
  const imports =
    assets && custom
      ? `import 'ziran/host';
const f = native('host.fopen')('/app/value.txt','rb');
console.log(native('host.fread')(f,1024));
native('host.fclose')(f);
`
      : custom
        ? `import { service } from 'ziran';
const storage = service('storage');
const scroll = service('scroll');
const ready = JSON.parse(storage('{"op":"ready"}') ?? '{}').ok;
const result = scroll('["absent",1]');
`
        : "";
  fs.writeFileSync(source, imports + "console.log(17);\n");
  execFileSync(compiler, [...args, path.join(reference, "runner")], {
    env: {
      ...process.env,
      ZIRAN_ROOT: process.cwd(),
      ZIRAN_WEB_RUNNER: "1",
      ZIRAN_WEB_ENGINE: "build",
      ...(custom ? { ZIRAN_WEB_PREPARE_PROVIDER: packs } : {}),
      ...(custom && assets ? { ZIRAN_WEB_PREPARE_ASSETS: "1" } : {})
    },
    stdio: "inherit"
  });
  fs.writeFileSync(source, imports + "console.log(23);\n");
  function offline() {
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
        ...args,
        path.join(output, "runner")
      ],
      { env }
    );
    assert.match(fs.readFileSync(trace, "utf8").trim(), /^\d+\s+execve\(.*= 0$/);
  }
  offline();
  if (assets) {
    const before = fs
      .readdirSync(output)
      .filter((name) => !name.startsWith("."))
      .map((name) => [name, fs.readFileSync(path.join(output, name))]);
    fs.writeFileSync(item, "edited file");
    offline();
    assert.deepEqual(
      before
        .filter(
          ([name, bytes]) => !fs.readFileSync(path.join(output, name)).equals(bytes)
        )
        .map(([name]) => name)
        .sort(),
      ["runner-assets.bin", "runner-guest.js"]
    );
  }
  if (custom) {
    // Changing the provider set must reject the pack and preserve the last output.
    fs.writeFileSync(
      source,
      `import {service} from 'ziran';
const theme = service('theme'); console.log(theme('{"op":"read"}'));`
    );
    const changed = spawnSync(compiler, [...args, path.join(output, "runner")], {
      env,
      encoding: "utf8"
    });
    assert.notEqual(changed.status, 0);
    assert.match(changed.stderr, /missing web SDK pack: .*runner-provider-/);
  }
  const files = [
    ...(assets ? ["runner-assets.bin"] : []),
    "runner-guest.js",
    "runner-native-module.mjs",
    "runner.html",
    "runner.js",
    "runner.wasm"
  ];
  for (const dir of assets ? [output] : [output, reference]) {
    assert.deepEqual(
      fs
        .readdirSync(dir)
        .filter((name) => !name.startsWith("."))
        .sort(),
      files
    );
  }
  for (const file of assets ? ["runner.html", "runner.js"] : files) {
    assert.ok(
      fs
        .readFileSync(path.join(output, file))
        .equals(fs.readFileSync(path.join(reference, file))),
      file
    );
  }
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
  try {
    const page = await browser.newPage();
    const errors = [];
    const requested = new Set();
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route("**/*", (route) => {
      const url = new URL(route.request().url());
      const file = url.pathname.slice(1);
      requested.add(file);
      return url.hostname === "127.0.0.1" && files.includes(file)
        ? route.fulfill({
            path: path.join(output, file),
            contentType: file.endsWith(".html")
              ? "text/html"
              : file.endsWith(".wasm")
                ? "application/wasm"
                : "text/javascript"
          })
        : route.abort();
    });
    await page.goto("http://127.0.0.1/runner.html");
    assert.equal(await page.title(), "ZX Runner");
    assert.ok(!requested.has("runner-guest.js"));
    for (const [view, text, expected] of [
      [
        false,
        `console.log(Document.parseHTMLUnsafe('<p>DOM guest</p>').body.textContent);`,
        "DOM guest"
      ],
      [
        false,
        assets && custom
          ? imports
          : custom
            ? imports + "console.log(42,ready,result);"
            : "console.log(42);",
        assets && custom ? "edited file" : custom ? "42 true false" : "42"
      ],
      [
        true,
        'export default <window title="test" w={200} h={200}><p>offline view</p></window>;',
        "offline view"
      ]
    ]) {
      fs.writeFileSync(source, text + "\n");
      const image = path.join(work, "guest.zx");
      execFileSync(compiler, ["build", source, "-o", image], { env });
      await page.goto(
        `http://127.0.0.1/runner.html?case=${encodeURIComponent(expected)}#guest`
      );
      const result = await page.evaluate(
        async (bytes) => {
          let output = "";
          const session = await window.openZx(
            new Uint8Array(bytes).buffer,
            (chunk) => (output += chunk)
          );
          if (session.view) {
            for (
              let frame = 0;
              frame < 120 && !document.body.textContent.includes("offline view");
              frame++
            ) {
              await new Promise(requestAnimationFrame);
            }
          }
          const result = {
            view: session.view,
            text: session.view ? document.body.textContent : output
          };
          session.dispose();
          return result;
        },
        [...fs.readFileSync(image)]
      );
      if (expected === "DOM guest") {
        for (const file of [
          "runner-native-module.mjs",
          "runner.wasm",
          "runner-assets.bin"
        ]) {
          assert.ok(!requested.has(file), `Unexpected DOM dependency: ${file}`);
        }
      }
      assert.equal(result.view, view);
      assert.ok(result.text.includes(expected), JSON.stringify(result));
      assert.deepEqual(errors, []);
    }
  } finally {
    await browser.close();
  }
  console.log(
    "PASS offline runner, DOM, console and view guests",
    assets ? "edited assets" : "five identical files",
    custom ? "with services" : "without services"
  );
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
