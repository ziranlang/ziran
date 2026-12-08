import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { serviceNames, type ZxProgram } from "../../src/zx/format.ts";
import { readCService } from "./c-service.ts";

export function webServices(program: ZxProgram, directories: Record<string, string>) {
  return serviceNames(program).flatMap((name) => {
    if (name === "apps") {
      const file = fileURLToPath(
        new URL("../apps/service/apps/web.ts", import.meta.url)
      );
      return [{ name, c: undefined, file, artifact: "service-apps.js" }];
    }
    if (!Object.hasOwn(directories, name)) {
      throw Error(`compiler did not resolve service ${name}`);
    }
    const directory = path.resolve(directories[name]),
      manifest = path.join(directory, "service.json");
    let contents: string;
    try {
      contents = fs.readFileSync(manifest, "utf8");
    } catch (error) {
      if (error.code === "ENOENT") {
        return [];
      }
      throw error;
    }
    const descriptor = JSON.parse(contents);
    if (
      descriptor === null ||
      typeof descriptor !== "object" ||
      Array.isArray(descriptor)
    ) {
      throw Error(`invalid service descriptor: ${manifest}`);
    }
    if (Object.hasOwn(descriptor, "c")) {
      if (
        ["prepare", "native", "android", "web", "ui"].some((key) =>
          Object.hasOwn(descriptor, key)
        )
      ) {
        throw Error(`invalid C service descriptor: ${manifest}`);
      }
      const c = readCService(descriptor.c, directory);
      return [{ name, c, file: undefined, artifact: `service-${name}.wasm` }];
    }
    if (typeof descriptor.web !== "string") {
      throw Error(`host service ${name} has no web provider`);
    }
    const file = fs.realpathSync(path.resolve(directory, descriptor.web));
    if (!file.startsWith(directory + path.sep) || !fs.statSync(file).isFile()) {
      throw Error(`invalid service source: ${descriptor.web}`);
    }
    return [{ name, c: undefined, file, artifact: `service-${name}.js` }];
  });
}
