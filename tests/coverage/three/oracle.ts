import fs from "node:fs";
import { execFileSync } from "node:child_process";
import { chromium } from "playwright-core";
import { providers } from "./providers.ts";

// Only the upstream reference needs a browser graphics context.
// Load the same locked npm files as the Node reference, entirely offline.
export async function providerReference() {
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
  const browser = await chromium.launch({
    headless: true,
    executablePath:
      env.CHROMIUM ?? execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    env,
    args: ["--mute-audio", "--enable-unsafe-swiftshader"]
  });
  try {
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
  } finally {
    await browser.close();
  }
}
