import { spawn, spawnSync } from "node:child_process";
import { once } from "node:events";
import {
  access,
  copyFile,
  mkdir,
  mkdtemp,
  readFile,
  rm,
  writeFile
} from "node:fs/promises";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { runInNewContext } from "node:vm";

const source = path.dirname(fileURLToPath(import.meta.url));
const repository = path.resolve(source, "../..");
const output = path.resolve(
  process.argv[2] ?? "/home/wao/Pictures/Entity account proposal/2026-12-10"
);
const siteFiles = [
  "index.html",
  "proposal.css",
  "proposal.js",
  "screens.js",
  "mockup.html",
  "mockup.css",
  "mockup.js"
];
const browserSize = { phone: [390, 780], desktop: [1240, 760] };
const { screens, variants } = runInNewContext(
  (await readFile(path.join(source, "screens.js"), "utf8")) +
    "\n({ screens, variants });"
);

async function copySite() {
  await mkdir(path.join(output, "assets"), { recursive: true });
  await Promise.all(
    siteFiles.map((file) => copyFile(path.join(source, file), path.join(output, file)))
  );
  const pictureSource = path.join(repository, "apps/waozi/entity/pictures/assets");
  const result = spawnSync(
    "python3",
    [
      "-c",
      `
from pathlib import Path
from PIL import Image
import json
import sys

source = Path(sys.argv[1])
manifest = json.loads((source / "pfp.json").read_text())
flower = next(icon for icon in manifest["icons"] if icon["name"] == "pfp/flower2")
x, y, w, h = (flower[k] for k in ("x", "y", "width", "height"))
with Image.open(source / manifest["image"]) as atlas:
    atlas.crop((x, y, x + w, y + h)).convert("RGBA").save(sys.argv[2])
`,
      pictureSource,
      path.join(output, "assets/entity-flower.png")
    ],
    { stdio: "inherit" }
  );
  if (result.error || result.status !== 0) {
    throw (
      result.error ?? new Error("Extracting Entity's bundled flower did not complete")
    );
  }
}

async function browserEndpoint(child) {
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(
      () => reject(new Error("Chromium did not start")),
      12000
    );
    child.once("error", (error) => {
      clearTimeout(timeout);
      reject(error);
    });
    child.once("exit", (code) => {
      clearTimeout(timeout);
      reject(new Error(`Chromium exited with code ${code}`));
    });
    child.stderr.on("data", (chunk) => {
      const endpoint = String(chunk).match(/DevTools listening on ws:\/\/([^/]+)/)?.[1];
      if (endpoint) {
        clearTimeout(timeout);
        resolve(`http://${endpoint}`);
      }
    });
  });
}

async function connect(endpoint) {
  const tabs = await (await fetch(`${endpoint}/json/list`)).json();
  const socket = new WebSocket(
    tabs.find((tab) => tab.type === "page").webSocketDebuggerUrl
  );
  await once(socket, "open");
  const pending = new Map();
  const events = new Map();
  let serial = 0;
  socket.addEventListener("message", ({ data }) => {
    const packet = JSON.parse(data);
    if (packet.id) {
      const operation = pending.get(packet.id);
      pending.delete(packet.id);
      if (packet.error) {
        operation?.reject(new Error(packet.error.message));
      } else {
        operation?.resolve(packet.result);
      }
    } else if (events.has(packet.method)) {
      const listeners = events.get(packet.method);
      events.delete(packet.method);
      for (const listener of listeners) {
        listener(packet.params);
      }
    }
  });
  function send(method, params = {}) {
    return new Promise((resolve, reject) => {
      const id = ++serial;
      const timeout = setTimeout(() => {
        pending.delete(id);
        reject(new Error(`Chromium timed out in ${method}`));
      }, 12000);
      pending.set(id, {
        resolve: (result) => {
          clearTimeout(timeout);
          resolve(result);
        },
        reject: (error) => {
          clearTimeout(timeout);
          reject(error);
        }
      });
      socket.send(JSON.stringify({ id, method, params }));
    });
  }
  function loadEvent() {
    return new Promise((resolve, reject) => {
      const timeout = setTimeout(
        () => reject(new Error("Document load timed out")),
        12000
      );
      events.set("Page.loadEventFired", [
        (event) => {
          clearTimeout(timeout);
          resolve(event);
        }
      ]);
    });
  }
  await send("Page.enable");
  await send("Network.enable");
  await send("Network.setBlockedURLs", { urls: ["https://*", "http://*"] });
  return { send, loadEvent, close: () => socket.close() };
}

async function navigate(browser, file, query, width, height) {
  await browser.send("Emulation.setDeviceMetricsOverride", {
    mobile: false,
    width,
    height,
    deviceScaleFactor: 1
  });
  const target = pathToFileURL(path.join(output, file));
  target.search = new URLSearchParams(query).toString();
  const loaded = browser.loadEvent();
  const result = await browser.send("Page.navigate", { url: target.href });
  await loaded;
  if (result.errorText) {
    throw new Error(`${target.href}: ${result.errorText}`);
  }
  const evaluation = await browser.send("Runtime.evaluate", {
    awaitPromise: true,
    returnByValue: true,
    expression: `document.fonts.ready.then(() => ({
      viewportWidth: innerWidth,
      contentWidth: document.documentElement.scrollWidth,
      contentHeight: document.documentElement.scrollHeight,
      heading: document.querySelector('h1')?.textContent,
      theme: document.documentElement.dataset.theme,
      screen: document.querySelector('#workspace')?.dataset.screen,
      screenRows: document.querySelectorAll('#screen-list article').length,
      screenLinks: document.querySelectorAll('#screen-list a').length,
      appRight: document.querySelector('.app')?.getBoundingClientRect().right,
      missingImages: [...document.images].filter(img => !img.complete || !img.naturalWidth).map(img => img.src),
      links: [...document.querySelectorAll('a[href]')].map(link => ({
        href: link.href,
        anchorMissing: link.getAttribute('href').startsWith('#') && !document.getElementById(link.hash.slice(1))
      })),
      controlsFit: [...document.querySelectorAll('.product-panel input, .product-panel a, .product-panel button')].every(control => {
        const rect = control.getBoundingClientRect();
        return rect.left >= 0 && rect.right <= innerWidth && rect.width > 0 && rect.height >= 44;
      })
    }))`
  });
  if (evaluation.exceptionDetails) {
    throw new Error(`${target.href}: could not inspect document`);
  }
  const page = evaluation.result.value;
  if (
    !page.heading ||
    page.contentWidth > width ||
    page.viewportWidth !== width ||
    page.missingImages.length ||
    page.appRight > width ||
    !page.controlsFit
  ) {
    throw new Error(
      `${target.href} at ${width}px has a layout, control or image problem:\n${JSON.stringify({ ...page, links: undefined })}`
    );
  }
  return page;
}

async function verifyLinks(pages) {
  const targets = new Set();
  for (const page of pages) {
    for (const { href, anchorMissing } of page.links) {
      const url = new URL(href);
      const file = url.protocol === "file:" ? fileURLToPath(url) : "";
      if (!file.startsWith(output + path.sep) || anchorMissing) {
        throw new Error(`Link does not resolve within the review folder: ${href}`);
      }
      if (url.pathname.endsWith("mockup.html")) {
        const id = url.searchParams.get("screen");
        const device = url.searchParams.get("device");
        const theme = url.searchParams.get("theme");
        if (
          !screens.some(([screen]) => screen === id) ||
          !variants.some(([layout, tone]) => layout === device && tone === theme)
        ) {
          throw new Error(`Invalid mockup link: ${href}`);
        }
      }
      targets.add(href);
      await access(file);
    }
  }
  return targets.size;
}

await copySite();
const profile = await mkdtemp(path.join(tmpdir(), "entity-account-review-"));
const child = spawn(
  "chromium",
  [
    "--headless",
    "--disable-background-networking",
    "--disable-component-update",
    "--no-default-browser-check",
    "--no-first-run",
    "--remote-debugging-port=0",
    `--user-data-dir=${profile}`,
    "about:blank"
  ],
  { stdio: ["ignore", "ignore", "pipe"] }
);
const closed = once(child, "close");
let browser;
try {
  browser = await connect(await browserEndpoint(child));
  const pages = [];
  for (const [device, theme] of variants) {
    const directory = path.join(output, "captures", `${device}-${theme}`);
    await mkdir(directory, { recursive: true });
    const [width, height] = browserSize[device];
    for (const [screen] of screens) {
      const page = await navigate(
        browser,
        "mockup.html",
        { screen, device, theme, capture: "1" },
        width,
        height
      );
      if (
        page.screen !== screen ||
        page.theme !== theme ||
        page.contentHeight > height
      ) {
        throw new Error(
          `Incorrect or clipped ${device} ${theme} capture for ${screen}`
        );
      }
      const { data } = await browser.send("Page.captureScreenshot", { format: "png" });
      await writeFile(
        path.join(directory, `${screen}.png`),
        Buffer.from(data, "base64")
      );
      pages.push(page);
    }
  }
  for (const [screen] of screens) {
    pages.push(
      await navigate(
        browser,
        "mockup.html",
        { screen, device: "phone", theme: "light" },
        320,
        690
      )
    );
  }
  for (const width of [320, 390, 1240]) {
    const page = await navigate(browser, "index.html", {}, width, 830);
    if (
      page.screenRows !== screens.length ||
      page.screenLinks !== screens.length * (variants.length + 1)
    ) {
      throw new Error("Proposal gallery is missing a screen or link");
    }
    pages.push(page);
  }
  const links = await verifyLinks(pages);
  console.log(
    `Rendered ${screens.length * variants.length} PNGs and verified ${links} link targets. Checked 320px phone, 390px phone and 1240px desktop layouts.`
  );
  console.log(output);
} finally {
  browser?.close();
  child.kill();
  await closed.catch(() => {});
  await rm(profile, { recursive: true, force: true });
}
