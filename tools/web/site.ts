import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { build } from "esbuild";
import { encode, OP, type ZxProgram } from "../../src/zx/format.ts";
import type { Binding, ScriptEntry } from "../../src/platform/web/website.ts";

const siteIndex = "application/vnd.ziran.site+json";

// The browser already has the HTML and media at their public URLs. Select
// the executable modules from the linked image without embedding the native
// view or copying its binary resources into the parser-blocking runtime.
function scriptImage(p: ZxProgram, entries: ScriptEntry[]) {
  const names = new Set(entries.map(([, name]) => name));
  const modules = new Map<number, number>();
  const functions = new Map<number, number>();
  p.modules.forEach((m, i) => {
    if (names.has(p.strings[m.id])) {
      modules.set(i, modules.size);
    }
  });
  p.functions.forEach((fn, i) => {
    if (modules.has(fn.module)) {
      functions.set(i, functions.size);
    }
  });
  function index(table: Map<number, number>, id: number) {
    const value = table.get(id);
    if (value === undefined) {
      throw Error("Invalid website script dependency");
    }
    return value;
  }
  const strings: string[] = [];
  const stringIds = new Map<number, number>();
  function string(id: number) {
    if (!stringIds.has(id)) {
      stringIds.set(id, strings.length);
      strings.push(p.strings[id]);
    }
    return stringIds.get(id);
  }
  return encode({
    modules: Array.from(modules.keys(), (i) => ({
      id: string(p.modules[i].id),
      slots: p.modules[i].slots,
      init: index(functions, p.modules[i].init),
      exports: p.modules[i].exports.map((e) => ({
        ...e,
        name: string(e.name),
        signature: string(e.signature)
      }))
    })),
    functions: Array.from(functions.keys(), (i) => {
      const fn = p.functions[i];
      return {
        ...fn,
        name: string(fn.name),
        module: index(modules, fn.module),
        code: fn.code.map((op) => {
          switch (op[0]) {
            case OP.STRING:
              return [op[0], op[1], string(op[2])];
            case OP.OBJECT:
              return op.map((v, i) => (i >= 2 && !(i % 2) ? string(v) : v));
            case OP.METHOD:
            case OP.METHOD_SPREAD:
              return [op[0], op[1], op[2], string(op[3]), ...op.slice(4)];
            case OP.CLOSURE:
              return [op[0], op[1], index(functions, op[2]), ...op.slice(3)];
            case OP.GLOBAL_GET:
              return [op[0], op[1], index(modules, op[2]), op[3]];
            case OP.GLOBAL_SET:
              return [op[0], index(modules, op[1]), op[2], op[3]];
            case OP.RESOURCE:
            case OP.SERVICE:
            case OP.VALUE_SERVICE:
            case OP.NATIVE:
              throw Error("Unsupported website script host dependency");
            default:
              return op;
          }
        })
      };
    }),
    strings,
    root: 0,
    entry: -1,
    view: -1
  });
}

async function scriptFiles(
  program: ZxProgram,
  staging: string,
  entries: ScriptEntry[],
  bindings: Binding[],
  files: Map<string, Uint8Array>
) {
  const ids = new Set<number>();
  for (const entry of entries) {
    if (!Array.isArray(entry) || entry.length !== 3) {
      throw Error("Invalid website script record");
    }
    const [id, name, role] = entry;
    const module = program.modules.find((m) => program.strings[m.id] === name);
    if (
      !["handler", "tag", "import", "dependency"].includes(role) ||
      !Number.isSafeInteger(id) ||
      id < 0 ||
      ids.has(id) ||
      !module ||
      (role !== "dependency" &&
        !module.exports.some((e) => program.strings[e.name] === "[[evaluate]]"))
    ) {
      throw Error("Invalid website script reference");
    }
    ids.add(id);
    if (role !== "tag") {
      continue;
    }
    // Separate URLs let the HTML parser own classic, defer, async and module
    // scheduling. This adapter contains no page logic or guest source.
    files.set(
      `_zx/${id}.js`,
      new TextEncoder().encode(`globalThis[Symbol.for("ziran.website")](${id});\n`)
    );
  }
  const image = path.resolve(staging, "scripts.zx");
  fs.writeFileSync(image, scriptImage(program, entries));
  const root = path.resolve(import.meta.dirname, "../..");
  const bundle = await build({
    stdin: {
      contents: `import {install} from "./src/platform/web/website.ts";
        import image from ${JSON.stringify(image)};
        install(image, ${JSON.stringify(entries)}, ${JSON.stringify(bindings)});`,
      resolveDir: root
    },
    loader: { ".zx": "binary" },
    bundle: true,
    write: false,
    platform: "browser",
    format: "iife",
    target: "es2022",
    minify: true
  });
  files.set("_zx/runtime.js", bundle.outputFiles[0].contents);
}

export async function publishSite(program: ZxProgram, staging: string, output: string) {
  const resources = program.resources ?? [];
  const manifest = resources.at(-1);
  if (manifest?.mime !== siteIndex) {
    return false;
  }
  const {
    files: routes,
    scripts,
    bindings
  } = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(manifest.bytes));
  if (!Array.isArray(scripts) || !Array.isArray(bindings)) {
    throw Error("Rebuild this website from HTML to compile page scripts into ZX");
  }
  if (!Array.isArray(routes) || !routes.length) {
    throw Error("Missing website entry document");
  }
  const files = new Map<string, Uint8Array>();
  for (const pair of routes) {
    if (!Array.isArray(pair) || pair.length !== 2) {
      throw Error("Invalid website resource record");
    }
    const [route, index] = pair;
    if (
      typeof route !== "string" ||
      !Number.isInteger(index) ||
      index < 0 ||
      index >= resources.length - 1 ||
      route.startsWith("_zx/") ||
      resources[index].mime === "text/javascript" ||
      files.has(route)
    ) {
      throw Error("Invalid website resource reference");
    }
    if (!files.size && resources[index].mime !== "text/html") {
      throw Error("Expected an HTML website entry");
    }
    files.set(route, resources[index].bytes);
  }
  if (scripts.length) {
    await scriptFiles(program, staging, scripts, bindings, files);
  }
  const entry = `${path.basename(output)}.html`;
  const homepage = files.get(routes[0][0])!;
  if (files.has(entry) && files.get(entry) !== homepage) {
    throw Error(`Website output name collides with another page: ${entry}`);
  }
  // A renamed entry still needs its original URL for links back to it.
  files.set(entry, homepage);
  const directory = path.dirname(output);
  fs.mkdirSync(directory, { recursive: true });
  const cache = path.join(path.dirname(path.dirname(staging)), "web-artifacts");
  const key = createHash("sha256").update(path.resolve(output)).digest("hex");
  const record = path.join(cache, `${key}.site.json`);
  const previous = new Map<string, string>(
    fs.existsSync(record) ? JSON.parse(fs.readFileSync(record, "utf8")) : []
  );
  const next = new Map<string, string>();
  const digest = (bytes: Uint8Array) =>
    createHash("sha256").update(bytes).digest("hex");
  const publish = new Set<string>();
  const remove = new Set<string>();
  // Validate the entire plan before touching output. Resources can come from
  // a previously built image with no source tree. Never follow directory or
  // leaf symlinks, or replace unrelated files in a shared output folder.
  for (const route of new Set([...files.keys(), ...previous.keys()])) {
    const parts = route.split("/");
    let target = directory;
    for (const [i, part] of parts.entries()) {
      if (!part || part === "." || part === ".." || /[\\:\0]/.test(part)) {
        throw Error(`Invalid website path: ${route}`);
      }
      const leaf = i === parts.length - 1;
      target = path.join(target, part);
      const stat = fs.lstatSync(target, { throwIfNoEntry: false });
      if (
        (!leaf && files.has(parts.slice(0, i + 1).join("/"))) ||
        (stat && (leaf ? !stat.isFile() : !stat.isDirectory()))
      ) {
        throw Error(`Conflicting website path: ${route}`);
      }
    }
    const bytes = files.get(route);
    const current = fs.existsSync(target) ? digest(fs.readFileSync(target)) : undefined;
    if (bytes) {
      const hash = digest(bytes);
      if (current && current !== hash && current !== previous.get(route)) {
        throw Error(`Website output would overwrite an unrelated file: ${route}`);
      }
      if (current !== hash) {
        publish.add(route);
      }
      if (current === previous.get(route) || current !== hash) {
        next.set(route, hash);
      }
    } else if (current && current === previous.get(route)) {
      remove.add(target);
    }
  }
  for (const route of publish) {
    const target = path.join(directory, route);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, files.get(route)!);
  }
  for (const target of remove) {
    fs.unlinkSync(target);
  }
  fs.mkdirSync(cache, { recursive: true });
  fs.writeFileSync(record, JSON.stringify([...next]));
  return true;
}
