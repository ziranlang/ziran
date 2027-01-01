import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { build } from "esbuild";
import { compileSource } from "../../src/platform/web/compile.ts";
import { decode, type ZxProgram } from "../../src/zx/format.ts";
import { readerSetup } from "../../src/zx/reader.ts";
import { webBindings } from "../../src/platform/web/execution.ts";
import type { Binding, ScriptEntry } from "../../src/platform/web/website.ts";

const siteIndex = "application/vnd.ziran.site+json";

// HTML parser scripts must be ready synchronously. Keep the verified script
// image and its index inside the bootstrap, never in an asynchronous fetch.
const websiteMarker = "ZX_WEBSITE_INLINE_IMAGE_AND_INDEX";

export async function websiteShell() {
  const root = path.resolve(import.meta.dirname, "../..");
  let reader: { file: string; inputs: string[]; sha256: string } | undefined;
  const setup = readerSetup("", false, (info) => {
    reader = info;
  });
  const bundle = await build({
    absWorkingDir: root,
    metafile: true,
    stdin: {
      contents: `${setup}
        import {install} from "./src/platform/web/website.ts";
        import {decode} from "./src/zx/format.ts";
        const [graph,index] = "${websiteMarker}".split(".");
        function bytes(data){return Uint8Array.from(atob(data),c=>c.charCodeAt(0));}
        const {scripts,bindings}=JSON.parse(new TextDecoder("utf-8",{fatal:true}).decode(bytes(index)));
        install(decode(bytes(graph)), scripts, bindings);`,
      sourcefile: "website-shell.js",
      resolveDir: root
    },
    loader: { ".wasm": "binary" },
    bundle: true,
    write: false,
    platform: "browser",
    format: "iife",
    // The parser loads a classic script. The bundled reader never needs its
    // Node-only URL for locating SDK files.
    define: { __ZIRAN_PRECOMPILED_IMAGE__: "true", "import.meta.url": "undefined" },
    target: "es2022",
    minify: true
  });
  if (
    !reader ||
    createHash("sha256").update(fs.readFileSync(reader.file)).digest("hex") !==
      reader.sha256
  ) {
    throw Error("ZX reader changed during website preparation");
  }
  const inputs = Object.keys(bundle.metafile.inputs)
    .filter((input) => input !== "website-shell.js")
    .map((input) => path.resolve(root, input))
    .filter((input) => input !== reader!.file);
  const body = Buffer.from(bundle.outputFiles[0].contents);
  const at = body.indexOf(websiteMarker);
  if (at < 1 || at !== body.lastIndexOf(websiteMarker)) {
    throw Error("Missing or ambiguous website image slot");
  }
  return {
    inputs: [...inputs, ...reader.inputs],
    payload: [body.subarray(0, at), body.subarray(at + websiteMarker.length)]
  };
}

async function scriptFiles(
  program: ZxProgram,
  staging: string,
  entries: ScriptEntry[],
  bindings: Binding[],
  files: Map<string, Uint8Array>
) {
  const started = Date.now();
  const prepare = process.env.ZIRAN_WEB_PREPARE_PROVIDER;
  const modules = new Map(program.modules.map((m) => [program.strings[m.id], m]));
  const ids = new Set<number>();
  for (const entry of entries) {
    if (!Array.isArray(entry) || entry.length !== 3) {
      throw Error("Invalid website script record");
    }
    const [id, name, role] = entry;
    const module = modules.get(name);
    if (
      !["handler", "tag", "module", "import", "dependency"].includes(role) ||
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
    if (role !== "tag" && role !== "module") {
      continue;
    }
    // Separate URLs let the HTML parser own classic, defer, async and module
    // scheduling. This adapter contains no page logic or guest source.
    files.set(
      `_zx/${id}.js`,
      new TextEncoder().encode(`globalThis[Symbol.for("ziran.website")](${id});\n`)
    );
  }
  // The script image has no resources. Validate and decode it once at export,
  // so the parser-blocking bootstrap only has to read ZX instruction data.
  const file = path.resolve(staging, "scripts.zx");
  const bytes = fs.readFileSync(file);
  if (process.env.ZIRAN_WEB_DOCUMENT === "runtime") {
    const shell = await websiteShell();
    const [before, after] = shell.payload;
    const index = Buffer.from(program.resources!.at(-1)!.bytes);
    files.set(
      "_zx/runtime.js",
      Buffer.concat([
        before,
        Buffer.from(bytes.toString("base64") + "." + index.toString("base64")),
        after
      ])
    );
    if (prepare) {
      const { saveWebsiteShell } = await import("./stock.ts");
      saveWebsiteShell(prepare, shell, started);
    }
    return;
  }
  let reader: { file: string; inputs: string[]; sha256: string } | undefined;
  const setup = prepare
    ? readerSetup("", false, (info) => {
        reader = info;
      })
    : undefined;
  const image = decode(bytes);
  if (image.resources?.length) {
    throw Error("Unexpected resources in website script image");
  }
  // Use the same ZX-to-JavaScript compiler as standalone web builds. The
  // factory is part of the static bundle, before parser-ordered scripts run.
  const factory = compileSource(image);
  // Numeric operations run in the image reader's C core, so a page that has one
  // carries the reader and decodes the image itself. JSON would drop the core.
  const { numeric, ...graph } = image;
  const calculates = [...webBindings(image).builtins].some((id) => numeric!.shape(id));
  const load = calculates
    ? `${setup ?? readerSetup()}
        import {decode} from "./src/zx/format.ts";
        import bytes from ${JSON.stringify(file)};
        const image = decode(bytes);`
    : `const image = JSON.parse(${JSON.stringify(JSON.stringify(graph))});`;
  const root = path.resolve(import.meta.dirname, "../..");
  const bundle = await build({
    absWorkingDir: root,
    metafile: !!prepare,
    stdin: {
      contents: `import {install} from "./src/platform/web/website.ts";
        ${load}
        install(image, ${JSON.stringify(entries)}, ${JSON.stringify(bindings)}, ${factory ?? "undefined"});`,
      sourcefile: "site-entry.js",
      resolveDir: root
    },
    loader: { ".wasm": "binary", ".zx": "binary" },
    bundle: true,
    write: false,
    platform: "browser",
    format: "iife",
    // The parser loads a classic script. The bundled reader never needs its
    // Node-only URL for locating SDK files.
    define: { __ZIRAN_PRECOMPILED_IMAGE__: "true", "import.meta.url": "undefined" },
    target: "es2022",
    minify: true
  });
  const runtime = bundle.outputFiles[0].contents;
  if (prepare && reader) {
    const digest = (data: Uint8Array) =>
      createHash("sha256").update(data).digest("hex");
    if (digest(fs.readFileSync(reader.file)) !== reader.sha256) {
      throw Error("ZX reader changed during website preparation");
    }
    const inputs = Object.keys(bundle.metafile!.inputs)
      .filter((input) => input !== "site-entry.js")
      .map((input) => path.resolve(root, input))
      .filter((input) => input !== reader!.file && input !== file);
    const index = program.resources!.at(-1)!;
    const key = createHash("sha256")
      .update(digest(index.bytes))
      .update(bytes)
      .digest("hex");
    const { saveWebsite } = await import("./stock.ts");
    saveWebsite(prepare, key, [...inputs, ...reader.inputs], runtime, started);
  }
  files.set("_zx/runtime.js", runtime);
}

export async function publishSite(
  program: ZxProgram,
  staging: string,
  output: string,
  folder: string
) {
  const resources = program.resources ?? [];
  const manifest = resources.at(-1);
  if (manifest?.mime !== siteIndex) {
    return false;
  }
  if (process.env.ZIRAN_WEB_AOT === "1") {
    throw Error("WebAssembly AOT requires an application image, received a website");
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
  // driver/build.c reads and writes the same record of what this build may replace.
  const record = path.join(folder, "sites.json");
  const written: Record<string, [string, string][]> = fs.existsSync(record)
    ? JSON.parse(fs.readFileSync(record, "utf8"))
    : {};
  const previous = new Map<string, string>(written[path.resolve(output)]);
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
  const kept = Object.entries(written).filter(([file]) =>
    fs.existsSync(path.dirname(file))
  );
  fs.writeFileSync(
    record,
    JSON.stringify({ ...Object.fromEntries(kept), [path.resolve(output)]: [...next] })
  );
  return true;
}
