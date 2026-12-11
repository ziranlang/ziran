import fs from "node:fs";
import { createHash } from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { buildSync, transformSync } from "esbuild";
import { ASYNC_RESULT, decode, OP, type ZxProgram } from "../../src/zx/format.ts";
import { buildCService } from "./c-service.ts";
import { buildNatives, nativeArtifacts, type NativeBuild } from "./natives.ts";
import { hasMountedService, webServices } from "./services.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

export function buildWeb(program: ZxProgram, output, directories, linked: NativeBuild) {
  const cExecutor = linked.features?.includes("c-executor") ?? false;
  if (
    cExecutor &&
    program.functions.some(
      (fn) => fn.result === ASYNC_RESULT || fn.code.some((op) => op[0] === OP.AWAIT)
    )
  ) {
    throw Error("async functions are unavailable in the WebAssembly C executor");
  }
  const selected = webServices(program, directories, cExecutor);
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
  for (const [source, name] of [
    ["src/zx/format.ts", "format.js"],
    ["src/platform/web/runtime.ts", "runtime.js"],
    ["src/platform/web/images.ts", "images.js"],
    ["src/platform/web/dialog.ts", "dialog.js"],
    ["src/platform/web/popover.ts", "popover.js"],
    ["src/platform/web/frames.ts", "frames.js"],
    ["src/platform/web/three.ts", "three.js"],
    ...(hasNatives ? [["src/platform/web/native.ts", "native.js"]] : []),
    ...(hasC ? [["src/platform/web/c-service.ts", "c-service.js"]] : [])
  ]) {
    const text = fs
      .readFileSync(path.resolve(root, source), "utf8")
      .replace('"../../zx/format.ts"', '"./format.js"')
      .replace('"./images.ts"', '"./images.js"')
      .replace('"./dialog.ts"', '"./dialog.js"')
      .replace('"./popover.ts"', '"./popover.js"')
      .replace('"./frames.ts"', '"./frames.js"')
      .replace('"./three.ts"', '"./three.js"');
    const js = transformSync(text, {
      loader: "ts",
      target: "es2022",
      format: "esm"
    }).code;
    fs.writeFileSync(path.join(output, name), js);
  }
  for (const service of hosted) {
    const artifact = path.join(output, service.artifact!);
    if (service.c) {
      buildCService(service.c, artifact);
      continue;
    }
    buildSync({
      entryPoints: [service.file],
      outfile: artifact,
      bundle: true,
      nodePaths: [path.join(root, "node_modules")],
      format: "esm",
      platform: "browser",
      target: "es2022",
      minify: true,
      legalComments: "eof"
    });
  }
  if (hasNatives) {
    buildNatives(root, output, natives);
  }
  fs.writeFileSync(
    path.join(output, "main.js"),
    `import {decode} from './format.js';\nimport {Runtime,mount} from './runtime.js';\n` +
      (hasLiveProvider ? `import {attachMountedApp} from './service-apps.js';\n` : "") +
      (hasC ? `import {prepareCService} from './c-service.js';\n` : "") +
      (hasNatives
        ? `import {prepareNatives} from './native.js';\nimport createNativeModule from './native-module.mjs';\n`
        : "") +
      hosted
        .map((s, i) =>
          s.c ? "" : `import {prepare as prepare${i}} from './${s.artifact}';\n`
        )
        .join("") +
      `const response=await fetch(new URL('./app.zx',import.meta.url));\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nconst bytes=new Uint8Array(await response.arrayBuffer());\nconst program=decode(bytes);\n` +
      // Providers prepare before the runtime exists. Resolve callable exports
      // lazily when handling a request, in the VM that owns the program state.
      `const portableExports=new Map();\n` +
      `const serviceHost={native(name){if(!runtime.native)throw Error('native module runtime is unavailable');return runtime.native(name);},portable(name){\n` +
      `if(typeof name!=='string'||!name)throw Error('portable export requires a name');\n` +
      `let callable;return (...args)=>{if(!callable){callable=portableExports.get(name);if(!callable){const matches=[];program.modules.forEach((m,module)=>m.exports.forEach((e,index)=>{if(program.strings[e.name]===name)matches.push({module,index});}));if(matches.length!==1)throw Error((matches.length?'ambiguous':'unknown')+' portable export '+name);const match=matches[0];callable=${cExecutor ? "natives.export(match.module,match.index)" : "runtime.export(program.strings[program.modules[match.module].id],name)"};if(typeof callable!=='function')throw Error('portable export is not callable: '+name);portableExports.set(name,callable);}}return callable(...args);};}};\n` +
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
      `addEventListener('pagehide',(e)=>{if(!e.persisted){for(const s of services.values())s.dispose();}});\n` +
      `const runtime=new Runtime(program,{callService:(name,request)=>{${cExecutor ? "syncServiceResources?.();" : ""}return services.get(name)?.call?.(request);},callValueService:(name,request)=>services.get(name)?.callValue?.(request,runtime),image:(id)=>services.get('graphics')?.image?.(id)});\n` +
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
            .join("") +
          `addEventListener('pagehide',(e)=>{if(!e.persisted)natives.dispose();});\n`
        : "") +
      (hosted.length
        ? `try{for(const s of services.values()){const ready=s.start?.();if(ready instanceof Promise)await ready;}}catch(error){for(const s of services.values())s.dispose();${hasNatives ? "natives.dispose();" : ""}throw error;}\n`
        : "") +
      `${cExecutor ? "await natives.start();" : "const startup=runtime.start();\nif(startup instanceof Promise)await startup;"}\n${program.view >= 0 ? `${hasLiveProvider ? "const view=" : ""}mount(runtime);` : ""}\n` +
      (hasLiveProvider ? `await attachMountedApp(runtime,bytes,view);\n` : "")
  );
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html>\n<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Ziran</title><style>body{margin:0;font:16px sans-serif;color:white;background:#202020}p{margin:8px 0}button{padding:6px;background:#333;color:inherit;border:0}</style><body><script type="module" src="./main.js"></script></body></html>\n'
  );
  // Ship one browser entry instead of exposing the runtime's source-file layout.
  // Unused presentation hosts (for example Three in a Lua window) tree-shake away.
  const bundle = buildSync({
    entryPoints: [path.join(output, "main.js")],
    bundle: true,
    write: false,
    metafile: true,
    format: "esm",
    platform: "browser",
    target: "es2022",
    external: ["./native-module.mjs"],
    legalComments: "eof"
  });
  for (const input of Object.keys(bundle.metafile!.inputs)) {
    const file = path.resolve(input);
    if (path.dirname(file) === path.resolve(output) && file.endsWith(".js")) {
      fs.rmSync(file);
    }
  }
  fs.writeFileSync(path.join(output, "main.js"), bundle.outputFiles![0].contents);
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
}

try {
  const [, , staging, output, directories, natives] = process.argv;
  if (!staging || !output || !directories || !natives) {
    throw Error("usage: build.ts STAGING OUTPUT_STEM SERVICE_DIRECTORIES NATIVE_BUILD");
  }
  buildWeb(
    decode(fs.readFileSync(path.join(staging, "app.zx"))),
    staging,
    JSON.parse(directories),
    JSON.parse(natives)
  );
  publishWeb(staging, output);
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
