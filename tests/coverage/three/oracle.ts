import fs from "node:fs";
import { execFileSync } from "node:child_process";
import os from "node:os";
import { chromium, type Browser } from "playwright-core";
import { providers } from "./providers.ts";

export async function withBrowser<T>(use: (browser: Browser) => Promise<T>) {
  const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" } as NodeJS.ProcessEnv;
  for (const key of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS",
    "SESSION_MANAGER",
    "GDK_DISPLAY"
  ]) {
    delete env[key];
  }
  // Chromium uses a short Unix socket path. Keep its temporary files in
  // the managed directory even when the absolute name exceeds that limit.
  const fd =
    process.platform === "linux" && os.tmpdir().length > 55
      ? fs.openSync(os.tmpdir(), "r")
      : undefined;
  if (fd !== undefined) {
    env.TMPDIR = `/proc/${process.pid}/fd/${fd}`;
  }
  try {
    const browser = await chromium.launch({
      headless: true,
      executablePath:
        env.CHROMIUM ??
        execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
      env,
      args: ["--mute-audio", "--enable-unsafe-swiftshader"]
    });
    try {
      return await use(browser);
    } finally {
      await browser.close();
    }
  } finally {
    if (fd !== undefined) {
      fs.closeSync(fd);
    }
  }
}

// Load the same locked npm files as the Node reference, entirely offline.
export async function providerReference() {
  return withBrowser(async (browser) => {
    const page = await browser.newPage({ offline: true });
    const read = (file: string) =>
      fs.readFileSync(
        new URL(`../../../node_modules/three/build/${file}`, import.meta.url),
        "utf8"
      );
    return await page.evaluate(
      async ({ core, entry, operation }) => {
        const moduleURL = (text: string) =>
          URL.createObjectURL(new Blob([text], { type: "text/javascript" }));
        const coreURL = moduleURL(core);
        const entryURL = moduleURL(entry.replaceAll("./three.core.js", coreURL));
        const api = await import(entryURL);
        const execute = new Function("THREE", `return (${operation})();`);
        return execute(api) as Record<string, unknown>;
      },
      {
        core: read("three.core.js"),
        entry: read("three.module.js"),
        operation: providers.toString()
      }
    );
  });
}
