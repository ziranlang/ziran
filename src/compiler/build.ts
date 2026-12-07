import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import {spawnSync} from "node:child_process";
import ts from "typescript";
import {encode} from "../zx/format.ts";
import {emitC,usesElement,root} from "./native.ts";
import {services,prepareServices} from "./services.ts";

function run(command,args,options) {
  const result=spawnSync(command,args,{stdio:"inherit",...options});
  if(result.error)throw result.error;
  if(result.status!==0)throw Error(`${command} exited with ${result.status ?? result.signal}`);
}

export function buildNative(p, output:string, interpreter = false) {
  fs.mkdirSync(path.dirname(output), { recursive: true });
  const source = output + ".c";
  if (!interpreter) fs.writeFileSync(source, emitC(p));
  const sources = ["src/zx/value.c", "src/zx/load.c", "src/zx/json.c", "src/zx/resources.c", "src/platform/posix/host.c", "src/platform/posix/documents.c"];
  const flags = [];
  if (interpreter && !usesElement(p,"svg")) flags.push("-DZIRAN_NO_SVG");
  if (interpreter && !p.resources?.some(resource => resource.mime.startsWith("image/"))) flags.push("-DZIRAN_NO_IMAGES");
  if (interpreter) sources.push("src/zx/execute.c");
  const selected = services(p,"native");
  if (selected.length) {
    const header = output+".services.h";
    prepareServices(p,"native",header);
    flags.push("-include",header);
    sources.push("modules/host/services.c",...selected.flatMap(s => s.sources));
    const packages = [...new Set(selected.flatMap(s => s.packages))];
    if (packages.length) {
      const pkg = spawnSync("pkg-config",["--cflags","--libs",...packages],{encoding:"utf8"});
      if (pkg.error) throw pkg.error;
      if (pkg.status !== 0) throw Error(`native host services require pkg-config packages: ${packages.join(", ")}\n${pkg.stderr.trim()}`);
      flags.push(...pkg.stdout.trim().split(/\s+/));
    }
  }
  if (p.view >= 0) {
    sources.push(
      "src/zx/ui.c",
      "src/zx/events.c",
      "src/ui/text_input.c",
      "src/ui/text_layout.c",
      "src/ui/select.c",
      "src/ui/bounds.c",
      "src/ui/dialog.c",
      "src/ui/pointer.c",
      "src/ui/svg.c",
      "src/platform/x11/text_field.c",
      "src/layout.c",
      "src/accessibility.c",
      "src/platform/x11/platform.c",
      "src/platform/x11/frame.c",
      "src/ui/damage.c",
      "src/platform/x11/clipboard.c",
      "src/ui/css/stylesheet.c","src/ui/css/computed.c","src/ui/css/selectors.c","src/ui/css/values.c",
      "src/platform/posix/zx_data.c",
      "src/platform/posix/data.c",
      "src/module.c",
    );
    const packages = ["xft","xrender"];
    if(usesElement(p,"svg")) {
      sources.push("modules/graphics/cairo_x11.c");packages.push("cairo-xlib");
    }
    if (p.resources?.some(resource => resource.mime.startsWith("image/"))) {
      sources.push("src/platform/x11/images.c","src/platform/x11/image_mask.c");
      packages.push("libpng","libwebp","xrender");
    }
    const pkg = spawnSync("pkg-config", ["--cflags", "--libs", ...packages], {
      encoding: "utf8",
    });
    if (pkg.status !== 0)
      throw Error(`native UI requires pkg-config packages: ${packages.join(", ")}`);
    flags.push(...pkg.stdout.trim().split(/\s+/), "-lX11", "-lfontconfig", "-lsqlite3");
    const sqlite = process.env.SQLITE_HOME ?? path.join(os.homedir(), ".local/sqlite3");
    if (fs.existsSync(path.join(sqlite, "lib/libsqlite3.so")))
      flags.push(`-I${path.join(sqlite, "include")}`, `-L${path.join(sqlite, "lib")}`, `-Wl,-rpath,${path.join(sqlite, "lib")}`);
  }
  run(
    process.env.CC ?? "cc",
    [
      "-std=gnu11",
      "-O2",
      "-Wall",
      "-Wextra",
      ...(interpreter ? (p.view >= 0 ? ["-DZIRAN_UI"] : []) : ["-DZIRAN_NATIVE"]),
      "-Isrc",
      "-Ibuild/zx",
      interpreter ? path.join(root,"src/zx/main.c") : source,
      ...sources.map((s) => path.resolve(root, s)),
      "-lm",
      ...flags,
      "-o",
      output,
    ],
    { cwd: root },
  );
}

export function buildWeb(program, output) {
  const selected = services(program,"web");
  fs.mkdirSync(output, { recursive: true });
  const providers = new Set(selected.map(s => `service-${s.name}.js`));
  for (const name of fs.readdirSync(output))
    if (/^service-[a-z][a-z0-9-]{0,62}\.js$/.test(name) && !providers.has(name))
      fs.unlinkSync(path.join(output,name));
  fs.writeFileSync(path.join(output, "app.zx"), encode(program));
  for (const [source, name] of [
    ["src/zx/format.ts", "format.js"],
    ["src/platform/web/runtime.ts", "runtime.js"],
    ["src/platform/web/images.ts", "images.js"],
    ["src/platform/web/dialog.ts", "dialog.js"],
    ...selected.map(s => [s.web,`service-${s.name}.js`]),
  ]) {
    const text = fs
      .readFileSync(path.resolve(root, source), "utf8")
      .replace('"../../zx/format.ts"', '"./format.js"')
      .replace('"./images.ts"', '"./images.js"')
      .replace('"./dialog.ts"', '"./dialog.js"');
    const js = ts.transpileModule(text, {
      compilerOptions: {
        target: ts.ScriptTarget.ES2022,
        module: ts.ModuleKind.ESNext,
      },
    }).outputText;
    fs.writeFileSync(path.join(output, name), js);
  }
  fs.writeFileSync(
    path.join(output, "main.js"),
    `import {decode} from './format.js';\nimport {Runtime,mount} from './runtime.js';\n`+
    selected.map((s,i) => `import {prepare as prepare${i}} from './service-${s.name}.js';\n`).join("")+
    `const services=new Map([${selected.map((s,i) => `[${JSON.stringify(s.name)},prepare${i}()]`).join(",")}]);\n`+
    `addEventListener('pagehide',()=>{for(const s of services.values())s.dispose();});\n`+
    `const response=await fetch('./app.zx');\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nconst runtime=new Runtime(decode(await response.arrayBuffer()),{callService:(name,request)=>services.get(name)?.call(request)});\nruntime.start();\n${program.view >= 0 ? "mount(runtime);" : ""}\n`,
  );
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html>\n<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Ziran</title><style>body{margin:0;font:16px sans-serif;color:white;background:#202020}p{margin:8px 0}button{padding:6px;background:#333;color:inherit;border:0}</style><body><script type="module" src="./main.js"></script></body></html>\n',
  );
}
