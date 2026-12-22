// A picture opened by path at run time must reach the C renderer in a browser.
// Run: node tests/ui/opened_file_browser.mjs [PROGRAM]. It builds one web page.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = fileURLToPath(new URL("../..", import.meta.url));
const compiler = path.resolve(
  process.argv[2] ?? path.join(root, "build/ziran-compile")
);
const directory = fs.mkdtempSync(path.join(os.tmpdir(), "opened-file-"));
const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0", ZIRAN_ROOT: root };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm",
  ".png": "image/png"
};
let browser;
try {
  const assets = path.join(root, "modules/assets");
  fs.mkdirSync(path.join(directory, "provider"));
  for (const name of ["service.json", "native.c", "paths.h", "web.ts"]) {
    fs.copyFileSync(path.join(assets, name), path.join(directory, "provider", name));
  }
  fs.writeFileSync(
    path.join(directory, "ziran.toml"),
    '[app]\nsource = "view.tsx"\n[services]\nassets = "provider"\n[dependencies]\n'
  );
  fs.writeFileSync(
    path.join(directory, "view.tsx"),
    `import { asset } from "${assets}/assets.ts";
// The path comes from app data; there is no static image import.
const paths = ["assets/probe.png"];
const picture = asset(paths[0]);
export default (
  <window title="Opened file" w={192} h={128} bg="#ffffff">
    <div>
      <img src={picture} w={128} h={128} />
    </div>
  </window>
);
`
  );
  execFileSync(compiler, ["update"], { cwd: directory, env, stdio: "ignore" });
  execFileSync(
    compiler,
    ["build", "view.tsx", "--target", "web", "-o", path.join(directory, "page")],
    { cwd: directory, env, stdio: ["ignore", "ignore", "inherit"], timeout: 240000 }
  );
  fs.mkdirSync(path.join(directory, "assets"), { recursive: true });
  execFileSync("convert", [
    "-size",
    "128x128",
    "xc:#ff00ff",
    path.join(directory, "assets/probe.png")
  ]);

  browser = await chromium.launch({
    executablePath: "/usr/bin/chromium",
    headless: true,
    // Chromium's socket path must stay short.
    env: { ...env, TMPDIR: "/tmp" },
    args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
  });
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.join(
      directory,
      decodeURIComponent(new URL(route.request().url()).pathname)
    );
    return fs.existsSync(file) && fs.statSync(file).isFile()
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 404 });
  });
  await page.goto("http://127.0.0.1/page.html");
  const shot = path.join(directory, "shot.png");
  let count = 0;
  for (let tries = 0; tries < 40 && count < 15000 && !errors.length; tries++) {
    await page.waitForTimeout(250);
    await page.screenshot({ path: shot });
    const pixels = execFileSync("convert", [shot, "-depth", "8", "rgb:-"], {
      maxBuffer: 1 << 24
    });
    count = 0;
    for (let at = 0; at < pixels.length; at += 3) {
      count += pixels[at] > 250 && pixels[at + 1] < 5 && pixels[at + 2] > 250;
    }
  }
  assert.deepEqual(errors, []);
  assert.ok(count >= 15000, `the opened picture covers ${count} pixels, not 128 x 128`);
  console.log(`ok: the opened picture covers ${count} pixels`);
} finally {
  await browser?.close();
  fs.rmSync(directory, { recursive: true, force: true });
}
