// Produce relocatable SDK packs. Only this SDK production step uses Node,
// esbuild and the C toolchain. The C driver checks and fits the raw payloads.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { createHash } from "node:crypto";
import { fileURLToPath, pathToFileURL } from "node:url";
import { usesWindowHost, type webServices } from "./services.ts";
import { websiteShell } from "./site.ts";
import { documentIntegrityMarker, writeShell } from "./build.ts";
import { buildEngines, staleInput, sourcePath } from "./engines.ts";
import { nativeArtifacts, type PreviewInputs } from "./natives.ts";

const zoneRoot = "/usr/share/zoneinfo/";
const root = fileURLToPath(new URL("../../", import.meta.url));
const hash = (data: Buffer) => createHash("sha256").update(data).digest("hex");

function chunk(bytes: Buffer) {
  const n = [];
  let length = bytes.length;
  while (length >= 128) {
    n.push(128 | (length & 127));
    length >>>= 7;
  }
  return Buffer.concat([Buffer.from([...n, length]), bytes]);
}

function pack(
  directory: string,
  name: string,
  files: string[],
  payload: Buffer[],
  started: number,
  providers: { base: string; name: string; wasm?: Buffer }[] = []
) {
  function input(file: string, relative: string) {
    if (!relative || relative.startsWith("../") || path.isAbsolute(relative)) {
      throw Error(`External stock input ${file}`);
    }
    const digest = hash(fs.readFileSync(file));
    if (fs.statSync(file).ctimeMs >= started) {
      throw Error(`Provider input changed during preparation: ${file}`);
    }
    return Buffer.concat([chunk(Buffer.from(relative)), Buffer.from(digest)]);
  }
  // Multiple service names can resolve to a single manifest. Emit one module
  // per name even when the source and header inputs are shared.
  const inputs = providers.flatMap(({ base, name, wasm }) =>
    wasm
      ? [input(base + "service.json", `@c-service/${name}/service.json`), chunk(wasm)]
      : [input(base + "service.json", `@provider/${name}/service.json`)]
  );
  for (const file of [...new Set(files)].sort()) {
    const provider = providers.find(({ base }) => file.startsWith(base));
    const relative = provider
      ? `@provider/${provider.name}/${file.slice(provider.base.length)}`
      : file.startsWith(zoneRoot)
        ? "@zoneinfo/" + file.slice(zoneRoot.length)
        : path.relative(root, file).split(path.sep).join("/");
    if (!provider || file !== provider.base + "service.json") {
      inputs.push(input(file, relative));
    }
  }
  const body = Buffer.concat([
    chunk(Buffer.from(`zx-web-v1/${name}`)),
    ...inputs,
    Buffer.from([0]),
    ...payload.map(chunk)
  ]);
  const target = path.join(directory, name + ".pack");
  const temp = `${target}.${process.pid}.tmp`;
  try {
    fs.writeFileSync(temp, Buffer.concat([Buffer.from(hash(body)), body]));
    fs.renameSync(temp, target);
  } finally {
    fs.rmSync(temp, { force: true });
  }
}

function serviceProviders(
  services: ReturnType<typeof webServices>,
  directories: Record<string, string | null>,
  output: string
) {
  const providers = services
    .filter(
      (s) =>
        s.name !== "apps" &&
        (s.c || !fs.realpathSync(directories[s.name]!).startsWith(root))
    )
    .map((service) => {
      const base = fs.realpathSync(directories[service.name]!) + path.sep;
      if (!service.c) {
        return { base, name: service.name, wasm: undefined };
      }
      const wasm = fs.readFileSync(path.join(output, service.artifact!));
      const module = new WebAssembly.Module(wasm);
      const exports = WebAssembly.Module.exports(module);
      if (
        WebAssembly.Module.imports(module).length ||
        !["memory", "zx_c_capacity", "zx_c_request", "zx_c_reply", "zx_c_call"].every(
          (name) =>
            exports.some(
              (e) =>
                e.name === name &&
                e.kind === (name === "memory" ? "memory" : "function")
            )
        )
      ) {
        throw Error(`Invalid C service module: ${service.name}`);
      }
      return { base, name: service.name, wasm };
    });
  // web:null has no adapter, but changing that manifest must invalidate the
  // pack. Android-only entries have a null directory bound into the key.
  const bound = new Set(services.map((service) => service.name));
  for (const [name, directory] of Object.entries(directories)) {
    if (directory && !bound.has(name)) {
      providers.push({
        base: fs.realpathSync(directory) + path.sep,
        name,
        wasm: undefined
      });
    }
  }
  return providers;
}

function documentInputs() {
  return [
    "tools/web/stock.ts",
    "tools/web/build.ts",
    "src/platform/web/compile.ts",
    "src/platform/web/flow.ts",
    "src/platform/web/execution.ts",
    "tools/web/services.ts",
    "src/platform/web/operations.ts",
    "src/platform/web/typed.ts",
    "src/zx/format.ts",
    "src/zx/opcodes.ts",
    "src/zx/reader.ts",
    "package-lock.json"
  ].map((file) => path.join(root, file));
}

function documentPayload(output: string, runtimeIntegrity: string) {
  const payload: Buffer[] = [fs.readFileSync(path.join(output, "index.html"))];
  const script = fs.readFileSync(path.join(output, "main.js"));
  if (runtimeIntegrity) {
    // Only the digest changes. Preserve esbuild's exact bytes around it.
    const at = script.indexOf(runtimeIntegrity);
    if (at < 0 || at !== script.lastIndexOf(runtimeIntegrity)) {
      throw Error("Missing or ambiguous document integrity slot");
    }
    payload.push(
      script.subarray(0, at + "sha256-".length),
      script.subarray(at + runtimeIntegrity.length)
    );
  } else {
    payload.push(script);
  }
  return payload;
}

// Script scheduling stays in the HTML parser. Bind the precompiled bootstrap
// to its exact script image and the route, script and binding records.
export function saveWebsite(
  directory: string,
  key: string,
  inputs: string[],
  runtime: Uint8Array,
  started: number
) {
  fs.mkdirSync(directory, { recursive: true });
  pack(
    directory,
    `website-${key}`,
    [...documentInputs(), path.join(root, "tools/web/site.ts"), ...inputs],
    [Buffer.from(runtime)],
    started
  );
}

export function saveWebsiteShell(
  directory: string,
  shell: Awaited<ReturnType<typeof websiteShell>>,
  started: number
) {
  fs.mkdirSync(directory, { recursive: true });
  pack(
    directory,
    "runtime-website",
    [...documentInputs(), path.join(root, "tools/web/site.ts"), ...shell.inputs],
    shell.payload,
    started
  );
}

// Plain pages have no service manifests or native module to compile. Build
// both kinds of reusable shells directly from the SDK, with no sample image.
async function stockDocument(
  directory: string,
  scratch: string,
  preview: boolean,
  started: number
) {
  const name = preview ? "preview-document" : "runtime-document";
  const inputs = new Set<string>();
  await writeShell(scratch, -1, true, inputs, name);
  const payload = documentPayload(scratch, preview ? "" : documentIntegrityMarker);
  pack(directory, name, [...documentInputs(), ...inputs], payload, started);
}

export async function saveDocument(
  directory: string,
  output: string,
  image: Uint8Array,
  preview: boolean,
  runtimeIntegrity: string,
  inputs: PreviewInputs,
  started: number,
  name: string,
  pinch: boolean,
  nativeImports: boolean,
  services: ReturnType<typeof webServices>,
  directories: Record<string, string | null>
) {
  if (!directory) {
    throw Error("Missing web document pack directory");
  }
  const prefix = process.env.ZIRAN_WEB_PREPARE_ASSETS === "1" ? "assets-" : "";
  const base =
    prefix +
    (preview
      ? "preview-document"
      : runtimeIntegrity
        ? "runtime-document"
        : `document-${hash(Buffer.from(image))}`) +
    (pinch ? "-pinch" : "") +
    (nativeImports ? "-linked" : "");
  const servicesPresent = services.length || Object.keys(directories).length;
  const variant = servicesPresent ? "services" : "provider";
  if (
    servicesPresent || nativeImports
      ? !new RegExp(`^${base}-${variant}-[a-f0-9]{64}$`).test(name)
      : name !== base
  ) {
    throw Error("Invalid document pack selection");
  }
  const engine =
    pinch || nativeImports || services.some((s) => s.native)
      ? await providerModule(name, output, inputs, services, directories)
      : undefined;
  const providers =
    engine?.providers ?? serviceProviders(services, directories, output);
  const files = documentInputs();
  for (const service of services) {
    if (service.name === "apps") {
      continue;
    }
    const directory = directories[service.name];
    if (!directory) {
      throw Error(`Missing document service: ${service.name}`);
    }
    if (!service.c) {
      files.push(path.join(directory, "service.json"));
    }
  }
  if (engine) {
    files.push(...engine.files);
  } else {
    if (providers.some((p) => p.wasm)) {
      files.push(path.join(root, "tools/web/c-service.ts"));
    }
    for (const file of inputs) {
      if (!inputs.tools.has(file) && fs.statSync(file).isFile()) {
        files.push(file);
      }
    }
  }
  const payload = documentPayload(output, runtimeIntegrity);
  if (engine) {
    // A browser document executes its own graph. Preserve the service module whole.
    payload.push(...engine.payload);
    for (const [entry, notice] of engine.notices) {
      payload.push(Buffer.from(entry), notice);
    }
  }
  fs.mkdirSync(directory, { recursive: true });
  pack(directory, name, files, payload, started, providers);
}

async function checkEngine(name: string, provider: string, wasm: Buffer) {
  const { default: createModule } = await import(pathToFileURL(provider).href);
  const engine = await createModule({ wasmBinary: wasm });
  for (const entry of [
    "_zx_web_init",
    "_zx_web_dispose",
    "_zx_web_alloc",
    "_zx_web_free"
  ]) {
    if (typeof engine[entry] !== "function") {
      throw Error(`Missing ${entry} in ${name}`);
    }
  }
  if (name.startsWith("assets-") && (!engine.FS?.mkdirTree || !engine.FS?.writeFile)) {
    throw Error(`Missing asset filesystem in ${name}`);
  }
  const address = engine._zx_web_alloc(32);
  if (!address) {
    throw Error(`Allocation failed in ${name}`);
  }
  engine._zx_web_free(address);
}

async function providerModule(
  name: string,
  output: string,
  inputs: PreviewInputs,
  services: ReturnType<typeof webServices>,
  directories: Record<string, string | null>
) {
  const glue = path.join(output, "native-module.mjs");
  const wasm = fs.readFileSync(path.join(output, "native-module.wasm"));
  const worker = "native-derive-worker.js";
  const notices = new Map<string, Buffer>();
  for (const entry of nativeArtifacts) {
    if (
      entry === "native-avif-licenses.txt" ||
      entry === "native-cairo-licenses.txt" ||
      entry === "native-theora-licenses.txt"
    ) {
      const file = path.join(output, entry);
      if (fs.existsSync(file)) {
        notices.set(entry, fs.readFileSync(file));
      }
      continue;
    }
    if (
      entry !== "native-module.mjs" &&
      entry !== "native-module.wasm" &&
      entry !== worker &&
      fs.existsSync(path.join(output, entry))
    ) {
      throw Error(`Additional provider artifact requires a source build: ${entry}`);
    }
  }
  await checkEngine(name, glue, wasm);
  const files = ["stock", "engines", "build", "services"].map((file) =>
    path.join(root, `tools/web/${file}.ts`)
  );
  if (name.includes("-zones-")) {
    files.push(zoneRoot + "tzdata.zi");
  }
  // Generated port archives and headers are build inputs only. Their code is
  // already linked into the checked Wasm. Keep the pinned recipes in the SDK.
  let theora: { include: string; built: bigint } | undefined;
  for (const [file, stamp] of inputs.generated) {
    if (fs.statSync(file, { bigint: true }).ctimeNs !== stamp) {
      throw Error(`Port input changed during preparation: ${file}`);
    }
    if (path.basename(file) === "licenses.txt") {
      const port = path.basename(path.dirname(file)).split("-")[0];
      const notice = notices.get(`native-${port}-licenses.txt`);
      if (!notice?.length || !notice.equals(fs.readFileSync(file))) {
        throw Error(`Missing or mismatched license for ${port}`);
      }
      // The pinned Theora recipe also builds Ogg. Its transitive headers
      // belong to that same generated include tree, outside the SDK.
      if (port === "theora") {
        const directory = path.dirname(file);
        const built = inputs.generated.get(path.join(directory, "lib/libtheoradec.a"));
        if (built === undefined) {
          throw Error("Missing Theora library stamp");
        }
        theora = { include: path.join(directory, "include") + path.sep, built };
      }
      if (port === "avif") {
        files.push(path.join(root, "tools/avif-sources.sh"));
      }
      files.push(path.join(root, "tools/kept.sh"));
    }
  }
  const providers = serviceProviders(services, directories, output);
  if (providers.some((p) => p.wasm)) {
    files.push(path.join(root, "tools/web/c-service.ts"));
  }
  for (const file of inputs) {
    if (inputs.tools.has(file) || inputs.generated.has(file)) {
      continue;
    }
    const stat = fs.statSync(file);
    if (!stat.isFile()) {
      continue;
    }
    if (theora && file.startsWith(theora.include)) {
      // A fresh recipe creates these headers before building its archive.
      if (fs.statSync(file, { bigint: true }).ctimeNs > theora.built) {
        throw Error(`Port header changed during preparation: ${file}`);
      }
      continue;
    }
    if (providers.some(({ base }) => file.startsWith(base))) {
      files.push(file);
      continue;
    }
    files.push(
      file.startsWith(zoneRoot) ? file : path.join(root, sourcePath(root, file))
    );
  }
  const script = path.join(root, "tools/web", worker);
  if (inputs.has(script) || fs.existsSync(path.join(output, worker))) {
    const bytes = fs.readFileSync(path.join(output, worker));
    if (!inputs.has(script) || !bytes.equals(fs.readFileSync(script))) {
      throw Error(`Mismatched worker for ${name}`);
    }
  }
  const payload: Buffer[] = [fs.readFileSync(glue), wasm];
  return { files, providers, payload, notices };
}

function runnerShell(output: string) {
  return ["index.html", "main.js", "guest.js"].map((file) =>
    fs.readFileSync(path.join(output, file))
  );
}

export async function saveRunner(
  directory: string,
  name: string,
  output: string,
  inputs: PreviewInputs,
  started: number,
  services: ReturnType<typeof webServices>,
  directories: Record<string, string | null>
) {
  if (!directory || !/^(assets-)?runner-(zones|provider)-[a-f0-9]{64}$/.test(name)) {
    throw Error("Invalid runner pack request");
  }
  const { files, providers, payload, notices } = await providerModule(
    name,
    output,
    inputs,
    services,
    directories
  );
  files.push(path.join(root, "package-lock.json"));
  for (const service of services) {
    if (service.name !== "apps" && !service.c) {
      files.push(path.join(directories[service.name]!, "service.json"));
    }
  }
  payload.push(Buffer.concat(runnerShell(output).map(chunk)));
  for (const [entry, notice] of notices) {
    payload.push(Buffer.from(entry), notice);
  }
  fs.mkdirSync(directory, { recursive: true });
  pack(directory, name, files, payload, started, providers);
}

// Keep the raw, uncut provider combination. Each consuming program fits it
// again from its own verified ZX graph, including after edits.
export async function saveProvider(
  directory: string,
  name: string,
  output: string,
  inputs: PreviewInputs,
  started: number,
  services: ReturnType<typeof webServices>,
  directories: Record<string, string | null>,
  locale: boolean
) {
  if (
    !directory ||
    !/^(assets-)?(preview-)?(console|view)(-async)?(-patterns)?(-services(-mounted)?(-images)?)?(-suspend)?(-compiled|-aot)?-(zones|provider)-[a-f0-9]{64}$/.test(
      name
    )
  ) {
    throw Error("Invalid web provider pack request");
  }
  const { files, providers, payload, notices } = await providerModule(
    name,
    output,
    inputs,
    services,
    directories
  );
  fs.mkdirSync(directory, { recursive: true });
  if (services.length || Object.keys(directories).length) {
    const inputs = new Set<string>();
    const page = await shell(
      output,
      /^(assets-)?(preview-)?view-/.test(name),
      locale,
      inputs,
      name.includes("preview-"),
      name.startsWith("assets-"),
      services,
      name.includes("-mounted-"),
      name.includes("-images-")
    );
    files.push(...inputs, path.join(root, "package-lock.json"));
    const hosted = services.some((s) => !s.native);
    payload.push(Buffer.concat([Buffer.of(Number(hosted)), ...page.map(chunk)]));
  }
  for (const [entry, notice] of notices) {
    payload.push(Buffer.from(entry), notice);
  }
  pack(directory, name, files, payload, started, providers);
}

async function shell(
  scratch: string,
  view: boolean,
  locale: boolean,
  inputs: Set<string>,
  preview: boolean,
  assets: boolean,
  services: ReturnType<typeof webServices>,
  mounted = false,
  opens = false
) {
  await writeShell(
    scratch,
    view ? 123456789 : -1,
    locale,
    inputs,
    preview ? "preview" : undefined,
    assets,
    services,
    mounted,
    opens
  );
  const js = fs.readFileSync(path.join(scratch, "main.js"));
  const marker = Buffer.from("123456789");
  const split =
    view &&
    !preview &&
    !mounted &&
    !usesWindowHost(services) &&
    !(opens && services.some((s) => !s.native));
  const at = split ? js.indexOf(marker) : js.length;
  if (split && (at < 0 || js.lastIndexOf(marker) !== at)) {
    throw Error("Ambiguous shell view index");
  }
  return [
    fs.readFileSync(path.join(scratch, "index.html")),
    js.subarray(0, at),
    js.subarray(at + (split ? marker.length : 0))
  ];
}

export async function buildStock(
  directory: string,
  names?: string[],
  preview = false,
  assets = false,
  documentsOnly = false
) {
  // A dependency discovered after compilation may already have changed before
  // its first digest. Check even when only one variant uses that dependency.
  const started = Date.now();
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "zx-stock-"));
  try {
    fs.mkdirSync(directory, { recursive: true });
    if (documentsOnly && (assets || names)) {
      throw Error("Plain document packs do not include assets or engine variants");
    }
    if (!assets && !names) {
      await stockDocument(directory, scratch, preview, started);
      if (!preview) {
        saveWebsiteShell(directory, await websiteShell(), started);
      }
      if (documentsOnly) {
        return;
      }
    }
    const engines = new Map<string, [Buffer, Buffer]>();
    const prefix = (assets ? "assets-" : "") + (preview ? "preview-" : "");
    const variants =
      names ??
      (preview
        ? [
            "console-patterns",
            "console-async-patterns",
            "view-patterns",
            "view-async-patterns"
          ]
        : undefined);
    const record = buildEngines(root, scratch, false, variants, {
      preview,
      assets,
      receive(name, glue, wasm) {
        engines.set(name, [glue, wasm]);
      }
    });
    const generators = [
      "tools/web/stock.ts",
      "tools/web/build.ts",
      "tools/web/services.ts",
      "src/platform/web/execution.ts",
      "package-lock.json"
    ].map((file) => path.join(root, file));
    for (const view of [false, true]) {
      if (
        !Object.keys(record.engines).some((n) =>
          n.startsWith(view ? "view" : "console")
        )
      ) {
        continue;
      }
      for (const locale of preview ? [false] : [false, true]) {
        const inputs = new Set<string>();
        const page = await shell(scratch, view, locale, inputs, preview, assets, []);
        pack(
          directory,
          `${prefix}shell-${view ? "view" : "console"}${locale ? "-locale" : ""}`,
          [...generators, ...inputs],
          page,
          started
        );
      }
    }
    if (!preview && engines.has("view-async-patterns")) {
      const inputs = new Set<string>();
      await writeShell(scratch, 0, true, inputs, "runner", assets);
      pack(
        directory,
        prefix + "shell-runner",
        [...generators, ...inputs],
        runnerShell(scratch),
        started
      );
    }
    for (const [name, payload] of engines) {
      const [glue, wasm] = payload;
      if (
        hash(glue) !== record.engines[name]["native-module.mjs"] ||
        hash(wasm) !== record.engines[name]["native-module.wasm"]
      ) {
        throw Error(`Corrupt engine for ${name}`);
      }
      // Instantiation checks imports and provider bindings as well as Wasm syntax.
      const provider = path.join(scratch, `${name}.mjs`);
      fs.writeFileSync(provider, glue);
      await checkEngine(prefix + name, provider, wasm);
      const reason = staleInput(root, record, name);
      if (reason) {
        throw Error(reason);
      }
      pack(
        directory,
        prefix + name,
        record.variants![name].inputs.map((file) => path.join(root, file)),
        payload,
        started
      );
    }
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}

if (
  process.argv[1] &&
  path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)
) {
  const options = process.argv.slice(3);
  const preview = options.includes("--preview");
  const assets = options.includes("--assets");
  const documents = options.includes("--documents");
  if (
    !process.argv[2] ||
    (assets && documents) ||
    options.length !== Number(preview) + Number(assets) + Number(documents)
  ) {
    throw Error("Usage: stock.ts DIRECTORY [--preview] [--assets | --documents]");
  }
  await buildStock(
    path.resolve(process.argv[2]),
    undefined,
    preview,
    assets,
    documents
  );
}
