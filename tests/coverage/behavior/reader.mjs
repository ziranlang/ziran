// Observe the utterances Orca queues for a compiled profile editor via AT-SPI.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { setTimeout as delay } from "node:timers/promises";
import { chromium } from "playwright-core";
import { ziran } from "../workflows/apps.ts";
import { openWeb, root } from "../components/browser.ts";

const output = process.argv[2];
assert(output && !path.resolve(output).startsWith(root + path.sep));
assert(
  process.env.XAUTHORITY?.includes("/xvfb-run.") &&
    /^:\d+$/.test(process.env.DISPLAY) &&
    process.env.DBUS_SESSION_BUS_ADDRESS &&
    process.env.HARMONY_DESKTOP_RECOVERY === "0",
  "Run in a private Xvfb and D-Bus session"
);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-reader-"));
const log = path.join(dir, "orca.log");
const base = execFileSync("git", ["rev-parse", "HEAD"], {
  cwd: root,
  encoding: "utf8"
}).trim();
const children = [];
const digest = (file) =>
  createHash("sha256").update(fs.readFileSync(file)).digest("hex");
let browser;
try {
  execFileSync("make", ["-s", "-j1", "build/ziran-compile"], { cwd: root });
  ziran("profile", dir);
  const inputs = {
    runner: digest(import.meta.filename),
    compiler: digest(path.join(root, "build/ziran-compile")),
    editor: digest(path.join(root, "tests/coverage/workflows/profile.tsx")),
    adapter: digest(path.join(root, "tests/coverage/workflows/apps.ts")),
    host: digest(path.join(root, "tests/coverage/components/browser.ts"))
  };
  for (const file of fs.readdirSync(dir).filter((name) => name.startsWith("view."))) {
    inputs[file] = digest(path.join(dir, file));
  }
  const env = {
    ...process.env,
    HOME: dir,
    XDG_CONFIG_HOME: dir,
    XDG_CACHE_HOME: dir,
    XDG_DATA_HOME: dir,
    XDG_RUNTIME_DIR: dir,
    GSETTINGS_BACKEND: "memory",
    LANG: "C.UTF-8",
    LC_ALL: "C.UTF-8",
    NO_AT_BRIDGE: "0",
    ACCESSIBILITY_ENABLED: "1",
    PULSE_SERVER: `unix:${dir}/muted`
  };
  for (const [name, args] of [
    ["xfwm4", ["--compositor=off"]],
    // Line-buffer the private debug trace so each action sees its own utterance.
    [
      "/usr/bin/python3",
      [
        "-c",
        `import runpy, sys
entry = runpy.run_path('/usr/bin/orca')
def trace_open(path, mode):
    return open(path, mode, buffering=1)
entry['main'].__globals__['open'] = trace_open
sys.exit(entry['main']())`,
        "--disable=speech,braille",
        "--debug",
        "--debug-file",
        log
      ]
    ]
  ]) {
    const child = spawn(name, args, {
      env,
      cwd: dir,
      stdio: ["ignore", "ignore", "ignore"]
    });
    children.push(child);
    await delay(1100);
    assert.equal(child.exitCode, null, `${name} did not start`);
  }
  browser = await chromium.launch({
    executablePath: execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    headless: false,
    env,
    args: ["--force-renderer-accessibility=complete", "--lang=en-US"]
  });
  const page = await browser.newPage();
  page.setDefaultTimeout(6000);
  const speech = () =>
    Array.from(
      fs.readFileSync(log, "utf8").matchAll(/SPEECH OUTPUT: '([^'\n]*)'/g),
      (m) => m[1].trim()
    ).filter(Boolean);
  async function listen(action, expected) {
    const from = speech().length;
    await action();
    let spoken = "";
    for (let i = 0; i < 35; i++) {
      await delay(100);
      spoken = speech().slice(from).join(" ");
      if (expected.every((token) => spoken.toLowerCase().includes(token))) {
        break;
      }
    }
    return spoken;
  }
  await page.goto(
    'data:text/html,<title>Control</title><button id="first">Start</button><button>Reader control</button>'
  );
  await page.bringToFront();
  await delay(2800);
  await page.locator("#first").focus();
  await delay(1200);
  const control = await listen(
    () => page.keyboard.press("Tab"),
    ["reader control", "button"]
  );
  assert.match(
    control,
    /reader control.*button/i,
    "Orca did not announce the independent control"
  );
  await openWeb(page, dir);
  await page.locator("#edit").waitFor();
  await delay(1100);
  const results = [];
  for (const [id, key, tokens] of [
    ["open-editor", "Tab", ["edit profile", "button"]],
    ["name-field", "Enter", ["display name", "entry", "required"]],
    ["opt-in", "Tab", ["weekly updates", "check box", "not checked"]],
    ["toggle-updates", "Space", ["checked"]],
    ["cancel", "Tab", ["cancel", "button"]],
    ["save", "Tab", ["save", "button"]]
  ]) {
    const observed = await listen(() => page.keyboard.press(key), tokens);
    const status =
      !(id === "toggle-updates" && /not checked|unchecked/i.test(observed)) &&
      tokens.every((token) => observed.toLowerCase().includes(token))
        ? "pass"
        : "fail";
    results.push({
      id,
      status,
      detail: `${key} · expected ${tokens.join(", ")} · Orca announced ${observed.slice(0, 300) || "nothing"}`,
      backends: { "Orca on Chromium": status }
    });
  }
  assert.equal(children[1].exitCode, null, "Orca exited during measurement");
  const version = execFileSync("dpkg-query", ["-W", "-f=${Version}", "orca"], {
    encoding: "utf8"
  });
  const scope = `Orca ${version} on private Linux AT-SPI with Chromium ${browser.version()}. One keyboard journey through a compiled ZX profile editor. Match names, roles and states in Orca’s queued speech with audio disabled. This excludes audio quality, mobile screen readers and WCAG certification.`;
  fs.writeFileSync(
    output,
    JSON.stringify(
      {
        base,
        inputs,
        measured: new Date().toISOString(),
        suites: [{ name: "reader", title: "Screen reader", scope, results }]
      },
      null,
      2
    ) + "\n"
  );
  for (const item of results) {
    console.log(item.status, item.detail);
  }
} finally {
  await browser?.close();
  for (const child of children.reverse()) {
    if (child.exitCode !== null || child.signalCode) {
      continue;
    }
    const done = new Promise((resolve) => child.once("close", resolve));
    child.kill("SIGTERM");
    const timer = setTimeout(() => child.kill("SIGKILL"), 2000);
    await done;
    clearTimeout(timer);
  }
  fs.rmSync(dir, { recursive: true, force: true });
}
