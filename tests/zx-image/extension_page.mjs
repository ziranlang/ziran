// A program that waits and has a busy loop runs as a page of a browser extension, whose
// policy is stricter than that of most pages. usage: extension_page.mjs [ZIRAN_COMPILE]
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import fs from "node:fs";
import { createServer } from "node:http";
import os from "node:os";
import path from "node:path";

const root = path.resolve(import.meta.dirname, "../..");
const compiler = process.argv[2] ?? path.join(root, "build/ziran-compile");
const scratch = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), "extension-")));
const folder = path.join(scratch, "extension");
const write = (file, text) => fs.writeFileSync(path.join(folder, file), text);
const id = "test@ziran.test";
const manifest = {
  manifest_version: 3,
  name: "Test",
  version: "1.0",
  content_security_policy: {
    extension_pages:
      "script-src 'self' 'wasm-unsafe-eval'; connect-src 'self' https: wss: http: ws:; object-src 'self'"
  }
};
const source = `
function mix(n: number) {
  let sum = 0;
  for (let i = 0; i < n; i++) sum = (sum * 31 + i) % 1000003;
  return sum;
}
setTimeout(() => console.log("sum " + mix(2000000)), 20);
`;

function mix(n) {
  let sum = 0;
  for (let i = 0; i < n; i++) {
    sum = (sum * 31 + i) % 1000003;
  }
  return sum;
}

/** What the page tells the server: what it prints, or why it shows an error. */
let tell;
const server = createServer((request, response) => {
  response.setHeader("Access-Control-Allow-Origin", "*");
  response.end();
  tell(decodeURIComponent(request.url.slice(2)));
});

const browsers = {
  Chromium(profile) {
    manifest.background = { service_worker: "open.js" };
    const extensions = ["--disable-extensions-except=", "--load-extension="];
    return [
      process.env.CHROMIUM || "/usr/bin/chromium",
      ...["--headless=new", "--no-first-run", `--user-data-dir=${profile}`],
      ...extensions.map((option) => option + folder),
      "about:blank"
    ];
  },
  Firefox(profile) {
    manifest.background = { scripts: ["open.js"] };
    manifest.browser_specific_settings = { gecko: { id } };
    fs.mkdirSync(path.join(profile, "extensions"), { recursive: true });
    const settings = {
      "xpinstall.signatures.required": false,
      "extensions.autoDisableScopes": 0,
      "datareporting.policy.dataSubmissionEnabled": false
    };
    fs.writeFileSync(
      path.join(profile, "user.js"),
      Object.entries(settings)
        .map(([name, value]) => `user_pref("${name}", ${value});\n`)
        .join("")
    );
    write("manifest.json", JSON.stringify(manifest));
    const archive = path.join(profile, "extensions", `${id}.xpi`);
    execFileSync("zip", ["-qr", archive, "."], { cwd: folder });
    return [
      process.env.FIREFOX || "firefox",
      ...["--headless", "--no-remote", "--profile", profile, "about:blank"]
    ];
  }
};

try {
  fs.mkdirSync(folder);
  const program = path.join(scratch, "page.ts");
  fs.writeFileSync(program, source);
  execFileSync(
    compiler,
    ["build", program, "--target", "web", "-o", path.join(folder, "page")],
    { env: { ...process.env, ZIRAN_ROOT: root } }
  );
  await new Promise((ready) => server.listen(0, "127.0.0.1", ready));
  const address = `http://127.0.0.1:${server.address().port}/?`;
  write(
    "tell.js",
    `const tell = (text) => fetch(${JSON.stringify(address)} + encodeURIComponent(text));
const { log } = console;
console.log = (...values) => {
  log(...values);
  tell(values.join(" "));
};
new MutationObserver(() => {
  const alert = document.querySelector("[role=alert]");
  if (alert) {
    tell("alert: " + alert.textContent);
  }
}).observe(document, { childList: true, subtree: true });
`
  );
  write(
    "open.js",
    `(globalThis.browser ?? chrome).tabs.create({ url: "page.html" });\n`
  );
  const page = fs.readFileSync(path.join(folder, "page.html"), "utf8");
  assert.match(page, /<title>/);
  write("page.html", page.replace("<title>", '<script src="tell.js"></script><title>'));

  for (const [name, options] of Object.entries(browsers)) {
    const told = new Promise((resolve) => {
      tell = resolve;
      setTimeout(resolve, 60000, "nothing for a minute").unref();
    });
    const [command, ...list] = options(path.join(scratch, name));
    write("manifest.json", JSON.stringify(manifest));
    const browser = spawn(command, list, { stdio: "ignore", detached: true });
    try {
      assert.equal(await told, `sum ${mix(2000000)}`, name);
    } finally {
      const ended = new Promise((resolve) => browser.once("exit", resolve));
      process.kill(-browser.pid, "SIGKILL");
      await ended;
    }
    console.log(`PASS a program in an extension of ${name}`);
  }
} finally {
  server.close();
  fs.rmSync(scratch, { recursive: true, force: true, maxRetries: 5 });
}
