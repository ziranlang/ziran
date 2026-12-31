import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import {
  hasMountedService,
  serviceNames,
  type ZxExports,
  type ZxProgram
} from "../../src/zx/format.ts";
import { readCService } from "./c-service.ts";

export interface NativeService {
  directory: string;
  sources: string[];
  packages: string[];
  features: string[];
  adapter?: string;
  register: string;
}

function contained(directory: string, relative: unknown, extension: string): string {
  if (typeof relative !== "string" || !relative.endsWith(extension)) {
    throw Error(`browser service file must end in ${extension} in ${directory}`);
  }
  const file = fs.realpathSync(path.resolve(directory, relative));
  if (!file.startsWith(directory + path.sep) || !fs.statSync(file).isFile()) {
    throw Error(`invalid browser service file: ${relative}`);
  }
  return file;
}

function readNativeService(
  value: Record<string, unknown>,
  directory: string,
  program: ZxExports,
  values = false
): NativeService {
  // The compiler validates and passes provider files with the link inputs.
  const optional = ["packages", "features", ...(values ? [] : ["files", "waits"])];
  const keys = Object.keys(value)
    .filter((key) => !optional.includes(key))
    .sort()
    .join(",");
  const packages = Object.hasOwn(value, "packages") ? value.packages : [];
  const features = Object.hasOwn(value, "features") ? value.features : [];
  const waits = Object.hasOwn(value, "waits") ? value.waits : [];
  if (
    keys !== (values ? "register,sources" : "adapter,register,sources") ||
    !Array.isArray(value.sources) ||
    value.sources.length === 0 ||
    !Array.isArray(packages) ||
    packages.some((name) => typeof name !== "string" || !/^[a-z0-9_]+$/.test(name)) ||
    !Array.isArray(features) ||
    features.some((name) => name !== "host-suspension") ||
    !Array.isArray(waits) ||
    waits.some((name) => typeof name !== "string" || !name) ||
    typeof value.register !== "string" ||
    !/^[A-Za-z_][A-Za-z0-9_]*$/.test(value.register)
  ) {
    throw Error(`invalid browser C service descriptor in ${directory}`);
  }
  return {
    directory,
    sources: value.sources.map((source) => contained(directory, source, ".c")),
    packages: packages as string[],
    features: [
      ...(features as string[]),
      // A request has its name in a text of its own or in one written as JSON.
      ...(program.strings.some((text) =>
        waits.some((name) => text === name || text.includes(JSON.stringify(name)))
      )
        ? ["host-suspension"]
        : [])
    ],
    adapter: values ? undefined : contained(directory, value.adapter, ".js"),
    register: value.register
  };
}

// `directories` maps each service the compiler resolved to its provider
// folder; null marks a service the compiler left unbound for the browser,
// such as an Android-only entry.
export function webServices(
  program: ZxProgram | (ZxExports & { serviceNames: string[] }),
  directories: Record<string, string | null>,
  cExecutor: boolean,
  unbound = new Set<string>()
) {
  const resolved =
    "functions" in program ? serviceNames(program) : program.serviceNames;
  const names = new Set([...resolved, ...Object.keys(directories)]);
  if (hasMountedService(program)) {
    names.add("apps");
  }
  return [...names].flatMap((name) => {
    if (name === "apps") {
      const file = fileURLToPath(
        new URL("../apps/service/apps/web.ts", import.meta.url)
      );
      return [
        { name, c: undefined, file, native: undefined, artifact: "service-apps.js" }
      ];
    }
    if (!Object.hasOwn(directories, name)) {
      throw Error(`compiler did not resolve service ${name}`);
    }
    const resolved = directories[name];
    if (resolved === null) {
      unbound.add(name);
      return [];
    }
    const directory = path.resolve(resolved),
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
        ["prepare", "native", "android", "web", "webExecutor", "ui"].some((key) =>
          Object.hasOwn(descriptor, key)
        )
      ) {
        throw Error(`invalid C service descriptor: ${manifest}`);
      }
      const c = readCService(descriptor.c, directory);
      return [
        {
          name,
          c,
          file: undefined,
          native: undefined,
          artifact: `service-${name}.wasm`
        }
      ];
    }
    const web = descriptor.web;
    // A service of the view needs the view in the engine.
    const linked = cExecutor && (program.view >= 0 || !descriptor.ui);
    if (linked && Object.hasOwn(descriptor, "webExecutor")) {
      const provider = descriptor.webExecutor;
      if (
        provider === null ||
        typeof provider !== "object" ||
        Array.isArray(provider)
      ) {
        throw Error(`invalid C executor service descriptor: ${manifest}`);
      }
      const native = readNativeService(
        provider,
        fs.realpathSync(directory),
        program,
        true
      );
      return [{ name, c: undefined, file: undefined, native, artifact: undefined }];
    }
    if (web === null) {
      unbound.add(name);
      return [];
    }
    if (typeof web === "object" && !Array.isArray(web)) {
      const native = readNativeService(web, fs.realpathSync(directory), program);
      return [{ name, c: undefined, file: undefined, native, artifact: undefined }];
    }
    if (typeof descriptor.web !== "string") {
      throw Error(`host service ${name} has no web provider`);
    }
    const file = fs.realpathSync(path.resolve(directory, descriptor.web));
    if (!file.startsWith(directory + path.sep) || !fs.statSync(file).isFile()) {
      throw Error(`invalid service source: ${descriptor.web}`);
    }
    return [
      { name, c: undefined, file, native: undefined, artifact: `service-${name}.js` }
    ];
  });
}

// The window adapter can suspend through Runtime while waiting for input.
export function usesWindowHost(services: ReturnType<typeof webServices>) {
  return services.some((s) => s.name === "host" && s.file);
}
