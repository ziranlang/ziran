import fs from "node:fs";
import { createHash } from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "esbuild";
import {
  ASYNC_RESULT,
  decode,
  hasMountedService,
  OP,
  type ZxProgram
} from "../../src/zx/format.ts";
import { buildCService } from "./c-service.ts";
import { buildNatives, nativeArtifacts, type NativeBuild } from "./natives.ts";
import { webServices } from "./services.ts";
import { publishSite } from "./site.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

export async function buildWeb(
  program: ZxProgram,
  output,
  directories,
  linked: NativeBuild,
  inputs?: Set<string>
) {
  const runner = process.env.ZIRAN_WEB_RUNNER === "1";
  const preview = !runner && process.env.ZIRAN_WEB_PREVIEW === "1";
  const cExecutor = linked.features?.includes("c-executor") ?? false;
  if (
    cExecutor &&
    program.functions.some(
      (fn) => fn.result === ASYNC_RESULT || fn.code.some((op) => op[0] === OP.AWAIT)
    )
  ) {
    throw Error("async functions are unavailable in the WebAssembly C executor");
  }
  const unbound = new Set<string>();
  const selected = webServices(program, directories, cExecutor, unbound);
  const nativeServices = selected.filter((s) => s.native);
  const nativeStringServices = nativeServices.filter((s) => s.native!.adapter);
  const natives: NativeBuild = {
    ...linked,
    initializers: [
      ...linked.initializers,
      ...nativeServices.map((s) => s.native!.register)
    ],
    sources: [...linked.sources, ...nativeServices.flatMap((s) => s.native!.sources)],
    includes: [...linked.includes, ...nativeServices.map((s) => s.native!.directory)],
    ports: [...linked.ports, ...nativeServices.flatMap((s) => s.native!.packages)],
    libraries: [
      ...(linked.libraries ?? []),
      ...nativeStringServices.map((s) => s.native!.adapter!)
    ]
  };
  const hosted = selected.filter((s) => !s.native);
  fs.mkdirSync(output, { recursive: true });
  const providers = new Set(hosted.map((s) => s.artifact));
  const hasC = hosted.some((s) => s.c);
  const hasNatives = natives.initializers.length > 0;
  const hasLiveProvider = hasMountedService(program);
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
  for (const service of hosted) {
    if (service.c) {
      buildCService(service.c, path.join(output, service.artifact!));
    }
  }
  if (hasNatives) {
    buildNatives(root, output, natives, inputs);
  }
  const appService = hosted.find((s) => s.name === "apps");
  const applicationEntry =
    `import {decode} from './src/zx/format.ts';\nimport {Runtime,mount,serviceHost as createServiceHost} from './src/platform/web/runtime.ts';\n` +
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
    `const response=await fetch(new URL('./app.zx',import.meta.url));\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nconst bytes=new Uint8Array(await response.arrayBuffer());\nasync function prepare(bytes,program){\n` +
    `const serviceHost=createServiceHost(program,()=>runtime,(module,index)=>${cExecutor ? "natives.export(module,index)" : "runtime.exportAt(module,index)"});\n` +
    `const serviceResources=${cExecutor ? "[...(program.resources ?? [])]" : "program.resources ?? []"};\n` +
    (cExecutor ? `let syncServiceResources;\n` : "") +
    `const services=new Map(await Promise.all([${hosted
      .map((s, i) => {
        const prepare = s.c
          ? `prepareCService(new URL('./${s.artifact}',import.meta.url))`
          : `prepare${i}(serviceHost,serviceResources)`;
        return `Promise.resolve(${prepare}).then(service=>[${JSON.stringify(s.name)},service])`;
      })
      .join(",")}]));\n` +
    `const runtime=new Runtime(program,{callService:(name,request)=>{${cExecutor ? "syncServiceResources?.();" : ""}return services.get(name)?.call?.(request);},callValueService:(name,request)=>services.get(name)?.callValue?.(request,runtime),image:(id)=>services.get('graphics')?.image?.(id)});\n` +
    // Standalone ZX scripts can initialize against an existing page. A mounted
    // application installs its own scoped lookup in mount().
    (program.view < 0
      ? `runtime.documentLookup=(query,byId)=>byId?document.getElementById(query):document.querySelector(query);\n`
      : "") +
    // Live editor previews replace the image in a webview that forbids blob scripts.
    (cExecutor || preview ? "" : `await runtime.prepare();\n`) +
    (hasNatives
      ? `const natives=await prepareNatives(createNativeModule,()=>runtime${cExecutor ? ",bytes" : ""});\nruntime.native=natives.native;\nruntime.nativeResource=natives.resource;\nruntime.rgbaImage=natives.rgbaImage;\nruntime.guestNative=natives.guestNative;\n` +
        (cExecutor
          ? `syncServiceResources=()=>natives.syncResources(serviceResources);\n`
          : "") +
        nativeStringServices
          .map(
            (s) =>
              `services.set(${JSON.stringify(s.name)},{call:(request)=>natives.service(${JSON.stringify(s.name)},request),${s.name === "graphics" ? "image:natives.graphicsImage," : ""}dispose(){natives.disposeService(${JSON.stringify(s.name)});}});\n`
          )
          .join("")
      : "") +
    `let disposed=false;\nreturn {runtime,dispose(){\n` +
    `if(disposed)return;disposed=true;\nfor(const s of services.values())s.dispose();\n` +
    (hasNatives ? `natives.dispose();\n` : "") +
    `},async start(){\n` +
    (hosted.length
      ? `for(const s of services.values()){const ready=s.start?.();if(ready instanceof Promise)await ready;}\n`
      : "") +
    (command ? `await services.get('process').run(async()=>{\n` : "") +
    (cExecutor
      ? "await natives.start();\n"
      : "const startup=runtime.start();\nif(startup instanceof Promise)await startup;\n") +
    (command ? `}${hasNatives ? ",natives.commandFiles()" : ""});\n` : "") +
    `}};}\n` +
    (preview
      ? `await launchPreview(bytes,prepare${program.view >= 0 ? ",mount" : ""}${hasLiveProvider ? ",attachMountedApp" : ""});\n`
      : `const app=await prepare(bytes,decode(bytes));\n` +
        `addEventListener('pagehide',(e)=>{if(!e.persisted)app.dispose();});\n` +
        `try{await app.start();}catch(error){app.dispose();throw error;}\n` +
        (program.view >= 0
          ? `${hasLiveProvider ? "const view=" : ""}mount(app.runtime);\n`
          : "") +
        (hasLiveProvider ? `await attachMountedApp(app.runtime,bytes,view);\n` : ""));
  const entry = runner
    ? runnerEntry(
        hosted,
        hasNatives,
        nativeStringServices.map((s) => s.name),
        nativeServices.filter((s) => !s.native!.adapter).map((s) => s.name),
        [...unbound]
      )
    : applicationEntry;
  if (runner) {
    fs.unlinkSync(path.join(output, "app.zx"));
    // Keep the picker independent of the VM. Only a guest document that
    // receives an image needs to import its executor and provider graph.
    await build({
      absWorkingDir: root,
      stdin: {
        contents: `import {install} from './tools/runner/web.ts';
          install(async (...args) => (await import('./guest.js')).open(...args));`,
        resolveDir: root
      },
      bundle: true,
      format: "esm",
      minify: true,
      external: ["./guest.js"],
      outfile: path.join(output, "main.js")
    });
  }
  // Start the independent webview requests together instead of discovering
  // them one after another as the entry module and native loader execute.
  const preload = preview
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
  const bundle = await build({
    absWorkingDir: root,
    stdin: { contents: entry, resolveDir: root, sourcefile: "main.js" },
    nodePaths: [path.join(root, "node_modules")],
    bundle: true,
    metafile: !!inputs,
    minify: runner,
    write: false,
    format: "esm",
    platform: "browser",
    target: "es2022",
    external: ["./native-module.mjs"],
    legalComments: "eof"
  });
  if (inputs) {
    for (const file of Object.keys(bundle.metafile!.inputs)) {
      if (file !== "main.js") {
        inputs.add(path.resolve(root, file));
      }
    }
  }
  fs.writeFileSync(
    path.join(output, runner ? "guest.js" : "main.js"),
    bundle.outputFiles![0].contents
  );
  return hasC;
}

// Only the selected host bindings enter a standalone runner. The program is
// supplied at runtime, and Wasm is imported only if an image needs it.
function runnerEntry(
  hosted: ReturnType<typeof webServices>,
  natives: boolean,
  nativeServices: string[],
  executorServices: string[],
  unbound: string[]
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
  const loader = natives
    ? `async()=>(await import('./native-module.mjs')).default`
    : "undefined";
  return [
    ...imports,
    `const services = new Map([${services.join(",")}])`,
    `export const open=(bytes,write)=>openImage(bytes,write,services,${loader},${JSON.stringify(nativeServices)},${JSON.stringify(executorServices)},${JSON.stringify(unbound)})`
  ].join(";\n");
}

/* Compile in the project cache, then publish only final entry-owned files. */
function publishWeb(staging: string, output: string) {
  const directory = path.dirname(output);
  const entry = path.basename(output);
  const files = fs.readdirSync(staging);
  const names = new Map<string, string>();
  for (const file of files) {
    if (!fs.statSync(path.join(staging, file)).isFile()) {
      throw Error(`web artifact must be a file: ${file}`);
    }
    const suffix =
      file === "index.html"
        ? ".html"
        : file === "main.js"
          ? ".js"
          : file === "native-module.wasm"
            ? ".wasm"
            : file === "app.zx"
              ? "-web.zx"
              : `-${file}`;
    names.set(file, entry + suffix);
  }
  const escaped = files.map((file) => file.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"));
  const references = new RegExp(`(?<![\\w.-])(?:${escaped.join("|")})(?![\\w.-])`, "g");
  const cache = path.join(path.dirname(path.dirname(staging)), "web-artifacts");
  const key = createHash("sha256").update(path.resolve(output)).digest("hex");
  const manifest = path.join(cache, `${key}.json`);
  const previous: string[] = fs.existsSync(manifest)
    ? JSON.parse(fs.readFileSync(manifest, "utf8"))
    : [];
  fs.mkdirSync(directory, { recursive: true });
  for (const [file, name] of names) {
    const source = path.join(staging, file);
    const destination = path.join(directory, name);
    if (/\.(?:js|mjs|html)$/.test(file)) {
      const text = fs.readFileSync(source, "utf8");
      fs.writeFileSync(
        destination,
        text.replace(references, (value) => names.get(value)!)
      );
    } else {
      fs.copyFileSync(source, destination);
    }
  }
  for (const name of previous) {
    if (path.basename(name) !== name) {
      throw Error("invalid web artifact record");
    }
    if (![...names.values()].includes(name)) {
      fs.rmSync(path.join(directory, name), { force: true });
    }
  }
  fs.mkdirSync(cache, { recursive: true });
  fs.writeFileSync(manifest, JSON.stringify([...names.values()]));
  names.delete("app.zx");
  return [...names.values()].map((name) => path.join(directory, name));
}

// The compiler can update just the ZX image when all of the host's inputs
// and outputs are unchanged. Never record a build that raced a source edit.
function recordPreview(
  record: string,
  inputs: Set<string>,
  outputs: string[],
  started: number
) {
  for (const file of [
    "build.ts",
    "services.ts",
    "natives.ts",
    "host-cache.ts",
    "c-service.ts"
  ]) {
    inputs.add(path.join(root, "tools/web", file));
  }
  inputs.add(process.execPath);
  inputs.add(path.join(root, "package-lock.json"));
  inputs.add(path.join(root, "node_modules/esbuild/package.json"));
  const rows = [];
  for (const file of [...inputs, ...outputs]) {
    if (file.includes("\n")) {
      return;
    }
    const stat = fs.statSync(file, { bigint: true });
    if (inputs.has(file) && stat.ctimeMs >= BigInt(started)) {
      return;
    }
    rows.push(`${stat.ctimeNs} ${stat.size} ${path.resolve(file)}\n`);
  }
  const temporary = `${record}.${process.pid}`;
  fs.writeFileSync(temporary, rows.join("") + "end\n");
  fs.renameSync(temporary, record);
}

try {
  const [, , staging, output, directories, natives, record] = process.argv;
  const started = Date.now();
  const inputs = record ? new Set<string>() : undefined;
  if (!staging || !output || !directories || !natives) {
    throw Error("usage: build.ts STAGING OUTPUT_STEM SERVICE_DIRECTORIES NATIVE_BUILD");
  }
  const services: Record<string, string | null> = JSON.parse(directories);
  const program = decode(fs.readFileSync(path.join(staging, "app.zx")));
  if (
    process.env.ZIRAN_WEB_RUNNER === "1" ||
    !(await publishSite(program, staging, output))
  ) {
    const hasC = await buildWeb(
      program,
      staging,
      services,
      JSON.parse(natives),
      inputs
    );
    const outputs = publishWeb(staging, output);
    if (record && inputs && !hasC) {
      for (const directory of Object.values(services)) {
        if (directory) {
          inputs.add(directory);
          const manifest = path.join(directory, "service.json");
          if (fs.existsSync(manifest)) {
            inputs.add(manifest);
          }
        }
      }
      recordPreview(record, inputs, outputs, started);
    }
  }
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
