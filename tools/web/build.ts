import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "esbuild";
import {
  decode,
  hasMountedService,
  OP,
  type ZxExports,
  type ZxProgram
} from "../../src/zx/format.ts";
import {
  useCExecutor,
  requireDocument,
  usesAsync,
  webBindings
} from "../../src/platform/web/execution.ts";
import { VALUE_BUILTIN } from "../../src/zx/opcodes.ts";
import { engineSetup, readerSetup } from "../../src/zx/reader.ts";
import { compileBundle } from "../../src/platform/web/compile.ts";
import { buildCService } from "./c-service.ts";
import type { Kept } from "./host-cache.ts";
import {
  buildNatives,
  compiledUnits,
  nativeArtifacts,
  PreviewInputs,
  type NativeBuild,
  type PreparedNative,
  webViewLibraries,
  webViewSources
} from "./natives.ts";
import { engineUses, fitEngine } from "./parts.ts";
import { usesWindowHost, webServices } from "./services.ts";
import { publishSite } from "./site.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

// Emitted in the private staging directory by compiler/driver/web_inputs.h.
interface EngineInputs extends ZxExports {
  provider?: string;
  asyncResult: boolean;
  operations: number[];
  builtins: number[];
  services: number[];
  natives: number[];
  methods: number[];
  values: number[];
}

export function readEngineInputs(
  staging: string,
  bindings: ReturnType<typeof webBindings>,
  image?: Uint8Array
) {
  const file = path.join(staging, "web-inputs.json");
  const inputs: EngineInputs | { graph: true; document?: string } = JSON.parse(
    fs.readFileSync(file, "utf8")
  );
  fs.unlinkSync(file);
  if ("graph" in inputs) {
    if (inputs.graph !== true) {
      throw Error("Invalid web graph selection");
    }
    if (inputs.document && image) {
      return { ...decode(image, bindings), document: inputs.document };
    }
    return undefined;
  }
  for (const id of inputs.operations) {
    bindings.operations.add(id);
  }
  for (const id of inputs.builtins) {
    bindings.builtins.add(id);
  }
  for (const id of inputs.natives) {
    bindings.natives.add(inputs.strings[id]);
  }
  for (const id of inputs.services) {
    const name = inputs.strings[id];
    if (!/^[a-z][a-z0-9-]{0,62}$/.test(name)) {
      throw Error("invalid service reference");
    }
    bindings.services.add(name);
  }
  return { ...inputs, serviceNames: [...bindings.services].sort() };
}

export async function buildWeb(
  program: ZxProgram | NonNullable<ReturnType<typeof readEngineInputs>>,
  output,
  directories,
  linked: NativeBuild,
  inputs?: PreviewInputs,
  image: Uint8Array = fs.readFileSync(path.join(output, "app.zx")),
  bindings = webBindings("functions" in program ? program : undefined),
  driverFit = false,
  kept: Kept = {}
) {
  const runner = process.env.ZIRAN_WEB_RUNNER === "1";
  const mode = process.env.ZIRAN_WEB_PREVIEW;
  const preview = !runner && (mode === "1" || mode === "prepare");
  const view = program.view >= 0 || runner;
  const opens = runner || linked.features?.includes("opens-images");
  const cExecutor = useCExecutor(
    bindings,
    view || linked.features?.includes("c-executor"),
    linked.engine
  );
  const runtimeDocument = process.env.ZIRAN_WEB_DOCUMENT === "runtime";
  if (runtimeDocument && (preview || view || cExecutor)) {
    throw Error("ZIRAN_WEB_DOCUMENT=runtime requires a fixed browser document");
  }
  if (!("functions" in program) && !cExecutor) {
    throw Error("Browser bundle requires the ZX instruction graph");
  }
  if ("functions" in program && !view && !linked.features?.includes("c-executor")) {
    requireDocument(program, bindings);
  }
  const unbound = new Set<string>();
  const started = Date.now();
  const selected = webServices(program, directories, cExecutor, unbound);
  const nativeServices = selected.filter((s) => s.native);
  const nativeStringServices = nativeServices.filter((s) => s.native!.adapter);
  // The program promises that no call of it waits for the browser, so its engine needs
  // neither Asyncify nor a way to leave a call. A call that would wait stops it.
  const waitSetting = process.env.ZIRAN_WEB_WAITS;
  if (waitSetting !== undefined && waitSetting !== "0" && waitSetting !== "1") {
    throw Error("ZIRAN_WEB_WAITS must be 0 or 1 when set");
  }
  const noWaits = waitSetting === "0" && cExecutor && !runner;
  const natives: NativeBuild = {
    ...linked,
    initializers: [
      ...linked.initializers,
      ...nativeServices.map((s) => s.native!.register)
    ],
    sources: [
      ...linked.sources,
      ...nativeServices.flatMap((s) => s.native!.sources),
      ...(view ? webViewSources(root) : [])
    ],
    includes: [...linked.includes, ...nativeServices.map((s) => s.native!.directory)],
    ports: [...linked.ports, ...nativeServices.flatMap((s) => s.native!.packages)],
    features: [
      ...new Set([
        // Only an engine that runs just this program can do without patterns.
        ...(linked.features ?? []).filter(
          (feature) =>
            feature !== "opens-images" &&
            (feature !== "zoneinfo" ||
              opens ||
              bindings.natives.has("time.zoneFile")) &&
            (feature !== "no-patterns" || (cExecutor && !runner && !preview))
        ),
        ...nativeServices.flatMap((s) => s.native!.features),
        // The browser window provider can wait for input and clipboard data.
        ...(cExecutor && usesWindowHost(selected) ? ["host-suspension"] : []),
        // An engine that receives images later needs the scheduler for any of them.
        ...(cExecutor ? ["c-executor"] : []),
        ...(cExecutor && (opens || usesAsync(program, bindings)) ? ["async"] : []),
        ...(view ? ["webgl2", "view"] : []),
        ...(noWaits ? ["no-waits"] : [])
      ])
    ].filter((feature) => !noWaits || feature !== "host-suspension"),
    libraries: [
      ...(linked.libraries ?? []),
      ...nativeStringServices.map((s) => s.native!.adapter!),
      ...(view ? webViewLibraries(root) : [])
    ]
  };
  const hosted = selected.filter((s) => !s.native);
  fs.mkdirSync(output, { recursive: true });
  const providers = new Set(hosted.map((s) => s.artifact));
  const hasC = hosted.some((s) => s.c);
  // Window imports use the built-in C host, with no module initializer.
  const pinch = program.strings.includes("onPinch");
  // The browser supplies html.document. Other bindings can use a linked
  // module while the page itself continues to execute in the browser.
  const nativeImports = [...bindings.natives].some((name) => name !== "html.document");
  const hasNatives =
    cExecutor || nativeImports || natives.initializers.length > 0 || pinch;
  const nativeAudio =
    !cExecutor && hasNatives && hosted.some((s) => s.name === "audio");
  const hasLiveProvider = hasMountedService(program);
  // Fixed views can resolve portable service callbacks by their module and export
  // indexes. The C executor verifies the image and owns its resources. Dynamic
  // images and providers that suspend through Runtime still need the full host.
  const fixedEngine = cExecutor && !runner && !preview && !hasLiveProvider;
  const hostedView =
    fixedEngine && view && !opens && hosted.length > 0 && !usesWindowHost(hosted);
  const engineOnly = fixedEngine && (!hosted.length || hostedView);
  const command = hosted.some((service) => service.name === "process");
  if (command && hasNatives) {
    natives.features = [...(natives.features ?? []), "command-files"];
  }
  for (const name of fs.readdirSync(output)) {
    if (
      (/^service-[a-z][a-z0-9-]{0,62}\.(js|wasm)$/.test(name) &&
        !providers.has(name)) ||
      (name === "c-service.js" && !hasC) ||
      (!hasNatives && nativeArtifacts.includes(name))
    ) {
      fs.unlinkSync(path.join(output, name));
    }
  }
  const prepare = process.env.ZIRAN_WEB_PREPARE_PROVIDER;
  const dependencies = prepare !== undefined ? new PreviewInputs() : undefined;
  // An intentionally unbound service returns undefined in a web application.
  // A missing manifest must not silently become such a service in a pack.
  if (dependencies) {
    const bound = new Set(selected.map((s) => s.name));
    for (const name of Object.keys(directories)) {
      if (!bound.has(name) && !unbound.has(name)) {
        throw Error(`Missing web service manifest: ${name}`);
      }
    }
  }
  // Services that the program no longer uses leave nothing.
  for (const name of kept.folder ? fs.readdirSync(kept.folder) : []) {
    if (name.startsWith("service-") && !providers.has(`${name}.wasm`)) {
      fs.rmSync(path.join(kept.folder!, name), { recursive: true, force: true });
    }
  }
  for (const service of hosted) {
    if (service.c) {
      buildCService(
        service.c,
        path.join(output, service.artifact!),
        dependencies,
        kept
      );
    }
  }
  const listed = path.join(output, "compiled");
  // A suspended bytecode frame can release the C stack. Linking even one LLVM
  // unit would require a private stack per task unless host I/O already does.
  const waits =
    natives.features?.includes("async") &&
    !noWaits &&
    !natives.features.includes("host-suspension");
  const ahead = process.env.ZIRAN_WEB_AOT === "1";
  let units: string[] = [];
  if (ahead) {
    if (
      !fixedEngine ||
      opens ||
      waits ||
      process.env.ZIRAN_NATIVE_PROFILE !== undefined
    ) {
      throw Error(
        "ZIRAN_WEB_AOT needs a fixed C engine without resumable calls or a native profile"
      );
    }
    // Emit one module from the exact linked image. Unlike selective units this
    // includes initializers, and allows LLVM to optimize across package boundaries.
    const compiler = path.resolve(
      root,
      process.env.BUILD_DIR || "build",
      "ziran-compile"
    );
    fs.mkdirSync(listed, { recursive: true });
    const file = path.join(listed, "program.ll");
    execFileSync(compiler, ["emit-native", "-", "--functions-only", "-o", file], {
      input: image,
      stdio: ["pipe", "inherit", "inherit"]
    });
    units = [file];
  } else if (cExecutor && !runner && !preview && !waits) {
    units = compiledUnits(listed);
  }
  const unsupportedPort = natives.ports.some(
    (port) =>
      ![
        "crypto_worker",
        "sqlite3",
        "libavif",
        "cairo",
        "theoradec",
        "freetype",
        "libjpeg",
        "libpng",
        "openssl"
      ].includes(port)
  );
  const documentPack = prepare !== undefined && !cExecutor;
  if (
    documentPack &&
    (runner ||
      hasLiveProvider ||
      !("functions" in program) ||
      !("document" in program) ||
      !program.document ||
      unsupportedPort ||
      (hasNatives && !nativeServices.length && !pinch && !nativeImports))
  ) {
    throw Error("This document requires a source build");
  }
  const documentAssets = documentPack && process.env.ZIRAN_WEB_PREPARE_ASSETS === "1";
  if (documentAssets && !nativeServices.length && !nativeImports) {
    throw Error("Document assets require a native filesystem");
  }
  const runnerAssets =
    runner && dependencies && process.env.ZIRAN_WEB_PREPARE_ASSETS === "1";
  if (documentAssets || runnerAssets) {
    natives.features = [...new Set([...(natives.features ?? []), "command-files"])];
  }
  if (hasNatives) {
    // The engine that an earlier preview prepared is fitted already.
    const fitted = inputs?.prepared?.identity === JSON.stringify(natives);
    if (documentPack || (runner && dependencies)) {
      if (runner && (unsupportedPort || !cExecutor)) {
        throw Error("This runner requires a source build");
      }
      buildNatives(root, output, natives, dependencies, [], false, kept);
    } else if (prepare !== undefined && dependencies) {
      if (
        !("provider" in program) ||
        !program.provider ||
        !cExecutor ||
        hasLiveProvider !== program.provider.includes("-services-mounted-") ||
        Boolean(selected.length || unbound.size) !==
          program.provider.includes("-services-") ||
        Boolean(natives.features?.includes("host-suspension")) !==
          program.provider.includes("-suspend-") ||
        Boolean(units.length && !ahead) !== program.provider.includes("-compiled-") ||
        unsupportedPort ||
        ahead !== program.provider.includes("-aot-") ||
        preview !== program.provider.includes("preview-") ||
        Boolean(opens) !== program.provider.includes("-images-")
      ) {
        throw Error("This web engine cannot be saved as a provider pack");
      }
      if (program.provider.startsWith("assets-")) {
        natives.features = [...new Set([...(natives.features ?? []), "command-files"])];
      }
      for (const service of selected) {
        if (service.name === "apps") {
          continue; // Bundled from the SDK, without a project manifest.
        }
        const directory = directories[service.name];
        if (!directory) {
          throw Error(`Missing SDK service: ${service.name}`);
        }
        if (!service.c) {
          dependencies.add(path.join(directory, "service.json"));
        }
      }
      buildNatives(root, output, natives, dependencies, units, ahead, kept);
      const { saveProvider } = await import("./stock.ts");
      await saveProvider(
        prepare,
        program.provider,
        output,
        dependencies,
        started,
        selected,
        directories,
        bindings.builtins.has(VALUE_BUILTIN.LOCALE)
      );
    } else {
      buildNatives(root, output, natives, inputs, units, ahead, kept);
    }
    if (cExecutor && !fitted) {
      // A preview runs every version of its program.
      const fixed = !runner && !opens && !preview;
      const how = { hosted: !engineOnly || hostedView, live: !units.length };
      if (!driverFit && "functions" in program) {
        fitEngine(output, fixed ? engineUses(program, bindings, how) : undefined);
      } else {
        // The driver retains operation and method sets. Report only the choices
        // made while resolving providers and compiling selective units.
        const realm = program.strings.some((text) => text.includes("ShadowRealm"));
        const flags = fixed
          ? Number(how.hosted) * 2 + Number(how.live) * 4 + Number(realm) * 8
          : 1;
        fs.writeFileSync(path.join(output, "web-fit"), Uint8Array.of(flags));
      }
    }
  }
  if (driverFit && !cExecutor) {
    fs.writeFileSync(path.join(output, "web-fit"), Uint8Array.of(16));
  }
  fs.rmSync(listed, { recursive: true, force: true });
  if (hasNatives) {
    if (inputs && mode === "prepare") {
      inputs.native = {
        identity: JSON.stringify(natives),
        sources: [...inputs].filter((file) => !inputs.generated.has(file))
      };
    }
  }
  // Only a standalone host knows its program at build time. The same ZX
  // compiler runs when the runner receives an image. Live previews replace
  // their image and never embed code for the initial version.
  const compiled =
    !runtimeDocument && !runner && !preview && !cExecutor && "functions" in program
      ? compileBundle(program)
      : undefined;
  const factory = compiled?.source;
  // Keep code and data together if a browser or CDN caches just one file.
  const integrity =
    runtimeDocument || factory || units.length || hostedView
      ? "sha256-" + createHash("sha256").update(image).digest("base64")
      : "";
  const emitShell = (assets: boolean) =>
    writeShell(
      output,
      program.view,
      runtimeDocument || bindings.builtins.has(VALUE_BUILTIN.LOCALE),
      documentPack || (runner && dependencies) ? dependencies : inputs,
      {
        runner,
        preview,
        view,
        opens,
        engineOnly,
        hostedView,
        hasLiveProvider,
        hasNatives,
        nativeAudio,
        cExecutor,
        runtimeDocument,
        compiled,
        integrity,
        hosted,
        nativeServices,
        unbound: [...unbound],
        engine: linked.engine,
        exportNames: hostedView
          ? program.modules.map((m) => m.exports.map((e) => program.strings[e.name]))
          : []
      },
      assets
    );
  if (runner) {
    fs.unlinkSync(path.join(output, "app.zx"));
  }
  await emitShell(documentAssets || runnerAssets);
  if (runner && dependencies) {
    if (!("provider" in program) || !program.provider) {
      throw Error("Missing runner pack identity");
    }
    const { saveRunner } = await import("./stock.ts");
    await saveRunner(
      prepare,
      program.provider,
      output,
      dependencies,
      started,
      selected,
      directories
    );
  }
  if (documentPack && dependencies) {
    const { saveDocument } = await import("./stock.ts");
    if (!("document" in program)) {
      throw Error("Missing document pack identity");
    }
    await saveDocument(
      prepare,
      output,
      image,
      preview,
      runtimeDocument ? integrity : "",
      dependencies,
      started,
      program.document,
      pinch,
      nativeImports,
      selected,
      directories
    );
  }
  // The source build has no archive. Only the consuming driver supplies it.
  if (documentAssets || runnerAssets) {
    await emitShell(false);
  }
  return hasC;
}

export const documentIntegrityMarker = "sha256-" + "_".repeat(44);

// Stock shells have no app-specific imports or code. Use the same entry and
// bundler for the SDK and for applications that link additional providers.
export async function writeShell(
  output: string,
  viewIndex: number,
  locale: boolean,
  inputs?: Set<string>,
  options:
    | "preview"
    | "runner"
    | "runtime-document"
    | "preview-document"
    | {
        runner: boolean;
        preview: boolean;
        view: boolean;
        opens?: boolean;
        engineOnly: boolean;
        hostedView: boolean;
        hasLiveProvider: boolean;
        hasNatives: boolean;
        nativeAudio: boolean;
        cExecutor: boolean;
        runtimeDocument: boolean;
        compiled?: ReturnType<typeof compileBundle>;
        integrity: string;
        hosted: ReturnType<typeof webServices>;
        nativeServices: ReturnType<typeof webServices>;
        unbound: string[];
        engine?: string[];
        exportNames: string[][];
      }
    | undefined = undefined,
  assets = false,
  stockServices: ReturnType<typeof webServices> = [],
  mounted = false,
  opensImages = false
) {
  const stockDocument =
    options === "runtime-document" || options === "preview-document";
  const fixed =
    !mounted && options !== "runner" && options !== "preview" && !stockDocument;
  const indexedView =
    fixed && !opensImages && viewIndex >= 0 && !usesWindowHost(stockServices);
  const stock = {
    runner: options === "runner",
    preview: options === "preview" || options === "preview-document",
    view: viewIndex >= 0,
    engineOnly: indexedView || (fixed && stockServices.every((s) => s.native)),
    hostedView: indexedView && stockServices.some((s) => !s.native),
    hasLiveProvider: mounted,
    hasNatives: !stockDocument,
    nativeAudio: false,
    cExecutor: !stockDocument,
    runtimeDocument: options === "runtime-document",
    integrity: options === "runtime-document" ? documentIntegrityMarker : "",
    hosted: stockServices.filter((s) => !s.native),
    nativeServices: stockServices.filter((s) => s.native),
    unbound: [],
    exportNames: [],
    opens: opensImages || options === "runner",
    compiled: undefined,
    engine: undefined
  };
  const {
    runner,
    preview,
    view,
    opens,
    engineOnly,
    hostedView,
    hasLiveProvider,
    hasNatives,
    nativeAudio,
    cExecutor,
    runtimeDocument,
    compiled,
    integrity,
    hosted,
    nativeServices,
    unbound,
    engine,
    exportNames
  } = typeof options === "object" ? options : stock;
  const appService = hosted.find((s) => s.name === "apps");
  const nativeStringServices = nativeServices.filter((s) => s.native!.adapter);
  const command = hosted.some((s) => s.name === "process");
  const hasC = hosted.some((s) => s.c);
  const factory = compiled?.source;
  // esbuild chooses short names by character frequency. Supply a stable
  // marker so an image edit cannot rename unrelated variables in the shell.
  const marker = documentIntegrityMarker;
  const request = integrity
    ? `,{integrity:${JSON.stringify(runtimeDocument ? marker : integrity)}}`
    : "";
  const documents = viewIndex < 0 && !engineOnly;
  // Hosted consoles keep Runtime for service adapters but run the same C
  // executor as standalone pages. Bind typed functions before starting it.
  const fixedNative = hasNatives && cExecutor && !preview && !runner;
  const prepareServices = `await Promise.all([${hosted
    .map((s, i) => {
      const prepare = s.c
        ? `prepareCService(new URL('./${s.artifact}',import.meta.url))`
        : `prepare${i}(serviceHost,${nativeAudio && s.name === "audio" ? "audioResources" : "serviceResources"})`;
      return `Promise.resolve(${prepare}).then(service=>[${JSON.stringify(s.name)},service])`;
    })
    .join(",")}])`;
  const applicationEntry =
    (assets ? `import {withAssets} from './tools/web/assets.ts';\n` : "") +
    (engineOnly
      ? `import {PageHost,pageServices} from './src/platform/web/page-host.ts';\n`
      : `import {decodeWeb} from './src/zx/format.ts';\nimport {Runtime,serviceHost as createServiceHost} from './src/platform/web/runtime.ts';\n`) +
    `import {pageErrors,pageInput} from './src/platform/web/input.ts';\n` +
    (preview ? `import {launchPreview} from './src/platform/web/preview.ts';\n` : "") +
    (hasLiveProvider
      ? `import {attachMountedApp} from ${JSON.stringify(appService!.file)};\n`
      : "") +
    (hasC ? `import {prepareCService} from './src/platform/web/c-service.ts';\n` : "") +
    (hasNatives
      ? `import {prepareNatives} from './src/platform/web/native.ts';\nimport createNativeModule from './native-module.mjs';\n`
      : "") +
    hosted
      .map((s, i) =>
        s.c ? "" : `import {prepare as prepare${i}} from ${JSON.stringify(s.file)};\n`
      )
      .join("") +
    `const response=await fetch(new URL('./app.zx',import.meta.url)${request});\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nlet bytes=new Uint8Array(await response.arrayBuffer());\n` +
    (fixedNative
      ? `const verify=async(bytes,expected)=>{
    const digest=new Uint8Array(await crypto.subtle.digest('SHA-256',bytes));
    if(Array.from(digest,n=>n.toString(16).padStart(2,'0')).join('')!==expected)throw Error('Compiled ZX checksum mismatch');
  };
if(createNativeModule.zxImage)await verify(bytes,createNativeModule.zxImage);
let factory=createNativeModule,zxTyped;
if(factory.zxTyped){
  const {id,image,code}=factory.zxTyped;
  await verify(bytes,image);
  const response=await fetch(new URL('./typed.wasm',import.meta.url));
  if(!response.ok)throw Error('Cannot load compiled ZX function');
  const binary=await response.arrayBuffer();
  await verify(binary,code);
  zxTyped={id,module:await WebAssembly.compile(binary)};
  factory=options=>createNativeModule({...options,zxTyped});
}
`
      : "") +
    `async function prepare(bytes,program){\n` +
    (hostedView
      ? `const serviceHost=pageServices(()=>${stockServices.length ? "createNativeModule.zxExports" : JSON.stringify(exportNames)},()=>runtime,(module,index)=>natives.export(module,index));\n`
      : engineOnly
        ? ""
        : `const serviceHost=createServiceHost(program,()=>runtime,(module,index)=>${cExecutor ? "natives.export(module,index)" : "runtime.exportAt(module,index)"});\n`) +
    `const serviceResources=${cExecutor ? "[...(program.resources ?? [])]" : "program.resources ?? []"};\n` +
    (nativeAudio ? `const audioResources=[];\n` : "") +
    (cExecutor || nativeAudio ? `let syncServiceResources;\n` : "") +
    (cExecutor ? `let publishServiceResources;\n` : "") +
    (hostedView
      ? "const services=new Map();\n"
      : `const services=new Map(${prepareServices});\n`) +
    // Line-buffer stdout exactly like native stdio: "line" writes already end a
    // line, stream bytes carry their own newlines, and a partial trailing line
    // flushes when the program finishes.
    `let stdout="";\n` +
    `const input=pageInput(),errors=pageErrors();\n` +
    `const write=(text,mode)=>{if(mode==="line")text+="\\n";input.wrote(text);stdout+=text;let at;\n` +
    `while((at=stdout.indexOf("\\n"))>=0){console.log(stdout.slice(0,at));stdout=stdout.slice(at+1);}};\n` +
    `const flush=()=>{if(stdout){console.log(stdout);stdout="";}errors.flush();};\n` +
    // A program can end itself at any time, also long after its start.
    (hasNatives
      ? `let over=false;\nconst ended=(status)=>{over=true;flush();${view ? "" : "if(status)errors.show();"}};\n`
      : "") +
    `const runtime=new ${engineOnly ? "PageHost" : "Runtime"}(program,{callService:(name,request)=>{${cExecutor || nativeAudio ? "syncServiceResources?.(name);" : ""}${cExecutor ? "const reply=services.get(name)?.call?.(request);publishServiceResources?.();return reply;" : "return services.get(name)?.call?.(request);"}},callValueService:(name,request)=>services.get(name)?.callValue?.(request,runtime),image:(id)=>services.get('graphics')?.image?.(id),write,writeError:errors.write,readInput:input.read${hasNatives ? ",ended" : ""}});\n` +
    (documents ? `const detachDocument=runtime.attachDocument();\n` : "") +
    (factory ? `runtime.installCompiled(${factory});\n` : "") +
    (hasNatives
      ? (assets
          ? `${fixedNative ? "" : "const "}factory=await withAssets(${fixedNative ? "factory" : "createNativeModule"},createNativeModule.zxAssets);\n`
          : "") +
        `const natives=await prepareNatives(${fixedNative || assets ? "factory" : "createNativeModule"},()=>runtime${cExecutor ? ",bytes" : ""});\n${fixedNative ? "if(zxTyped&&!zxTyped.bound)throw Error('Compiled ZX binding unavailable');\n" : ""}runtime.native=natives.native;\nruntime.nativeResource=natives.resource;\nruntime.rgbaImage=natives.rgbaImage;\nruntime.guestNative=natives.guestNative;\n` +
        (hostedView
          ? `natives.syncResources(program.resources);natives.syncResources(serviceResources);\nfor(const [name,service] of ${prepareServices})services.set(name,service);\n`
          : "") +
        (!cExecutor
          ? `natives.importResources("application/vnd.ziran.distribution+json");\n`
          : "") +
        (cExecutor
          ? `syncServiceResources=()=>natives.syncResources(serviceResources);\npublishServiceResources=()=>natives.publishResources(serviceResources);\n`
          : nativeAudio
            ? `natives.importResources("audio/");\nnatives.syncResources(audioResources);\nsyncServiceResources=name=>{if(name==="audio")natives.syncResources(audioResources);};\n`
            : "") +
        nativeStringServices
          .map(
            (s) =>
              `services.set(${JSON.stringify(s.name)},{call:(request)=>natives.service(${JSON.stringify(s.name)},request),callValue:(request)=>natives.valueService(${JSON.stringify(s.name)},request),${s.name === "graphics" ? "image:natives.graphicsImage," : ""}dispose(){natives.disposeService(${JSON.stringify(s.name)});}});\n`
          )
          .join("")
      : "") +
    `let disposed=false;\nreturn {runtime,errors,${view ? "ui:(container,failure)=>over?undefined:natives.ui(container,failure),exportAt:(module,index)=>natives.export(module,index)," : ""}dispose(){\n` +
    `if(disposed)return;disposed=true;\nfor(const s of services.values())s.dispose?.();\n` +
    (documents ? `detachDocument();\n` : "") +
    (hasNatives ? `natives.dispose();\n` : "") +
    `},async start(){\n` +
    (hosted.length
      ? `for(const s of services.values()){const ready=s.start?.();if(ready instanceof Promise)await ready;}\n`
      : "") +
    (command ? `await services.get('process').run(async()=>{\n` : "") +
    (cExecutor
      ? `await natives.start(${view ? "document.body" : ""});\n`
      : "const startup=runtime.start();\nif(startup instanceof Promise)await startup;\n") +
    (command ? `}${hasNatives ? ",natives.commandFiles()" : ""});\n` : "") +
    `flush();\n` +
    `}};}\n` +
    (preview
      ? `await launchPreview(bytes,prepare${view ? ",(app,failure)=>app.ui(document.body,failure)" : ""}${hasLiveProvider ? ",attachMountedApp" : ""});\n`
      : `const app=await prepare(bytes,${engineOnly ? `{view:${viewIndex}${hostedView ? ",resources:[]" : ""}}` : "await decodeWeb(bytes)"});\n` +
        (hasLiveProvider ? "" : "bytes=undefined;\n") +
        `addEventListener('pagehide',(e)=>{if(!e.persisted)app.dispose();});\n` +
        `try{await app.start();}catch(error){app.dispose();${viewIndex < 0 ? "app.errors.show(error);" : ""}throw error;}\n` +
        (view
          ? `${hasLiveProvider ? "const view=" : ""}app.ui(document.body,(error)=>{app.dispose();reportError(error);});\n`
          : "") +
        (hasLiveProvider
          ? `await attachMountedApp(app.runtime,bytes,view,app.exportAt);\n`
          : ""));
  const entry = runner
    ? runnerEntry(
        hosted,
        hasNatives,
        nativeStringServices.map((s) => s.name),
        nativeServices.filter((s) => !s.native!.adapter).map((s) => s.name),
        [...unbound],
        engine ?? [],
        assets
      )
    : applicationEntry;
  if (runner) {
    // Keep the picker independent of the VM. Only a guest document that
    // receives an image needs to import its executor and provider graph.
    const picker = await build({
      absWorkingDir: root,
      metafile: !!inputs,
      stdin: {
        sourcefile: "runner-picker.js",
        contents: `import {install} from './zx-runner/web.ts';
          install(async (...args) => (await import('./guest.js')).open(...args));`,
        resolveDir: root
      },
      bundle: true,
      format: "esm",
      minify: true,
      external: ["./guest.js"],
      outfile: path.join(output, "main.js")
    });
    if (inputs) {
      for (const file of Object.keys(picker.metafile!.inputs)) {
        if (file !== "runner-picker.js") {
          inputs.add(path.resolve(root, file));
        }
      }
    }
  }
  // Fetch the image while the host module downloads and parses. The standalone
  // runner has no bundled image and waits for the user to select one.
  // Browsers ignore integrity on as="fetch" hints. The fetch above checks the image.
  const preload = !runner
    ? '<link rel="preload" as="fetch" crossorigin href="./app.zx">' +
      (hasNatives
        ? '<link rel="modulepreload" href="./native-module.mjs"><link rel="preload" as="fetch" crossorigin href="./native-module.wasm">'
        : "")
    : "";
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html>\n<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Ziran</title>' +
      preload +
      '<style>body{margin:0;font:16px sans-serif;color:white;background:#202020}p{margin:8px 0}button{padding:6px;background:#333;color:inherit;border:0}</style><body><script type="module" src="./main.js"></script></body></html>\n'
  );
  // Resolve the original TypeScript graph once. Tree shaking removes unused
  // hosts (for example Three in a Lua window) without staging adapter scripts.
  // A standalone image already includes the compiler's output. Runners and
  // previews must still compile newly supplied images in the browser.
  const fixedView = !!factory && !hosted.length && !hasNatives && !hasLiveProvider;
  // The reader travels with the host so a saved page and an editor preview
  // can reopen the same graph without a server or a second compiler.
  const failed = runner ? "" : "pageErrors().show(error);";
  let reader: { file: string; inputs: string[]; sha256: string } | undefined;
  const setup = engineOnly
    ? engineSetup(failed)
    : readerSetup(
        failed,
        true,
        inputs
          ? (info) => {
              reader = info;
            }
          : undefined
      );
  const bundle = await build({
    loader: { ".wasm": "binary" },
    define: {
      __ZIRAN_PRECOMPILED_IMAGE__: String(fixedView),
      __ZIRAN_INCLUDE_NUMERIC__: String(!fixedView || compiled!.usesNumeric),
      // A program that another one brings may open a window.
      __ZIRAN_WINDOW__: String(view || opens || preview),
      __ZIRAN_LOCALE__: String(opens || preview || locale)
    },
    absWorkingDir: root,
    stdin: {
      contents: setup + entry,
      resolveDir: root,
      sourcefile: "main.js"
    },
    nodePaths: [path.join(root, "node_modules")],
    bundle: true,
    metafile: !!inputs,
    minify: true,
    write: false,
    format: "esm",
    // A program shares the page's global object and may remove or replace its members.
    banner: { js: `const {${ownGlobals}}=globalThis;` },
    platform: "browser",
    target: "es2022",
    external: ["./native-module.mjs"],
    legalComments: "eof"
  });
  if (inputs) {
    if (reader) {
      if (
        createHash("sha256").update(fs.readFileSync(reader.file)).digest("hex") !==
        reader.sha256
      ) {
        throw Error("ZX reader changed during bundling");
      }
      for (const file of reader.inputs) {
        inputs.add(file);
      }
    }
    for (const file of Object.keys(bundle.metafile!.inputs)) {
      if (file !== "main.js" && path.resolve(root, file) !== reader?.file) {
        inputs.add(path.resolve(root, file));
      }
    }
  }
  const bytes = bundle.outputFiles![0].contents;
  const script = Buffer.from(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (runtimeDocument && !stockDocument) {
    const at = script.indexOf(marker);
    if (
      at < 0 ||
      at !== script.lastIndexOf(marker) ||
      integrity.length !== marker.length
    ) {
      throw Error("Missing or ambiguous document digest marker");
    }
    script.write(integrity, at, "ascii");
  }
  fs.writeFileSync(path.join(output, runner ? "guest.js" : "main.js"), script);
}

/** What the page's runner itself uses of the language. */
const ownGlobals =
  "Object,Array,Map,Set,WeakMap,WeakSet,WeakRef,Symbol,String,Number,Boolean,BigInt," +
  "Math,JSON,Date,RegExp,Promise,Proxy,Reflect,Function,Error,TypeError,RangeError," +
  "ReferenceError,SyntaxError,DataView,ArrayBuffer,Uint8Array,Int8Array,Uint16Array," +
  "Int32Array,Uint32Array,Float32Array,Float64Array,BigInt64Array,BigUint64Array," +
  "TextDecoder,TextEncoder,WebAssembly";

// Only the selected host bindings enter a standalone runner. The program is
// supplied at runtime, and Wasm is imported only if an image needs it.
function runnerEntry(
  hosted: ReturnType<typeof webServices>,
  natives: boolean,
  nativeServices: string[],
  executorServices: string[],
  unbound: string[],
  engine: string[],
  assets: boolean
) {
  const imports = [
    `import {openImage} from './src/platform/web/runner.ts'`,
    `import {prepareCService} from './src/platform/web/c-service.ts'`
  ];
  const services = hosted.map((service, index) => {
    let prepare = `prepare${index}`;
    if (service.c) {
      prepare = `()=>prepareCService(new URL('./${service.artifact}',import.meta.url))`;
    } else if (service.name === "apps") {
      prepare = `async()=>{const apps=await import(${JSON.stringify(service.file)});
        return {...apps.prepare(),attach:apps.attachMountedApp}}`;
    } else {
      imports.push(
        `import {prepare as ${prepare}} from ${JSON.stringify(service.file)}`
      );
    }
    return `[${JSON.stringify(service.name)},${prepare}]`;
  });
  if (assets) {
    imports.push(`import {withAssets} from './tools/web/assets.ts'`);
  }
  const loader = assets
    ? `async()=>{const factory=(await import('./native-module.mjs')).default;return withAssets(factory,zxRunnerAssetDigest)}`
    : natives
      ? `async()=>(await import('./native-module.mjs')).default`
      : "undefined";
  return [
    ...imports,
    `const services = new Map([${services.join(",")}])`,
    `export const open=(bytes,write)=>openImage(bytes,write,services,${loader},${JSON.stringify(nativeServices)},${JSON.stringify(executorServices)},${JSON.stringify(unbound)},${JSON.stringify(engine)})`
  ].join(";\n");
}

export async function compileWeb(
  staging: string,
  output: string,
  directories: string,
  natives: string,
  preview: boolean,
  kept: Kept & { folder: string },
  prepared?: PreparedNative,
  engine = false
) {
  const inputs = preview ? new PreviewInputs() : undefined;
  if (inputs) {
    inputs.prepared = prepared;
  }
  const services: Record<string, string | null> = JSON.parse(directories);
  const image = fs.readFileSync(path.join(staging, "app.zx"));
  const bindings = webBindings();
  const program =
    (engine ? readEngineInputs(staging, bindings, image) : undefined) ??
    decode(image, bindings);
  if (
    process.env.ZIRAN_WEB_RUNNER !== "1" &&
    "functions" in program &&
    (await publishSite(program, staging, output, kept.folder))
  ) {
    return { site: true };
  }
  const hasC = await buildWeb(
    program,
    staging,
    services,
    JSON.parse(natives),
    inputs,
    image,
    bindings,
    engine,
    kept
  );
  if (inputs && !hasC) {
    for (const directory of Object.values(services)) {
      if (directory) {
        inputs.add(directory);
        const manifest = path.join(directory, "service.json");
        if (fs.existsSync(manifest)) {
          inputs.add(manifest);
        }
      }
    }
  }
  return { site: false, inputs: hasC ? undefined : inputs };
}
