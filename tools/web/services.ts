import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { serviceNames, type ZxProgram } from "../../src/zx/format.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

// Resolve the descriptor directory for one service name. The explicit
// ZIRAN_SERVICE_PATH environment variable lists colon-separated root
// directories that each may hold <service>/service.json; it is searched
// first and honored only when set. When no entry provides the service, the
// core modules directory is used exactly as before, so nothing is searched
// implicitly and no alternative provider is ever substituted for a selected
// one: an invalid descriptor on the path fails the build.
function serviceDirectory(name: string): string {
  const override = process.env.ZIRAN_SERVICE_PATH;
  if (override) {
    for (const entry of override.split(":")) {
      if (!entry) {
        continue;
      }
      const base = path.resolve(entry);
      const manifest = path.join(base, name, "service.json");
      if (fs.existsSync(manifest)) {
        return path.join(base, name);
      }
    }
  }
  return path.join(root, "modules", name);
}

export function webServices(program: ZxProgram) {
  return serviceNames(program).map((name) => {
    const directory = serviceDirectory(name),
      manifest = path.join(directory, "service.json");
    const descriptor = JSON.parse(fs.readFileSync(manifest, "utf8"));
    if (typeof descriptor.web !== "string") {
      throw Error(`host service ${name} has no web provider`);
    }
    const file = fs.realpathSync(path.resolve(directory, descriptor.web));
    if (!file.startsWith(directory + path.sep) || !fs.statSync(file).isFile()) {
      throw Error(`invalid service source: ${descriptor.web}`);
    }
    return { name, file };
  });
}
