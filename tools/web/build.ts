import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import ts from "typescript";
import { buildSync } from "esbuild";
import { decode } from "../../src/zx/format.ts";
import { webServices } from "./services.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");

export function buildWeb(program, output) {
  const selected = webServices(program);
  fs.mkdirSync(output, { recursive: true });
  const providers = new Set(selected.map((s) => `service-${s.name}.js`));
  for (const name of fs.readdirSync(output)) {
    if (/^service-[a-z][a-z0-9-]{0,62}\.js$/.test(name) && !providers.has(name)) {
      fs.unlinkSync(path.join(output, name));
    }
  }
  for (const [source, name] of [
    ["src/zx/format.ts", "format.js"],
    ["src/platform/web/runtime.ts", "runtime.js"],
    ["src/platform/web/images.ts", "images.js"],
    ["src/platform/web/dialog.ts", "dialog.js"],
    ["src/platform/web/popover.ts", "popover.js"],
    ["src/platform/web/frames.ts", "frames.js"]
  ]) {
    const text = fs
      .readFileSync(path.resolve(root, source), "utf8")
      .replace('"../../zx/format.ts"', '"./format.js"')
      .replace('"./images.ts"', '"./images.js"')
      .replace('"./dialog.ts"', '"./dialog.js"')
      .replace('"./popover.ts"', '"./popover.js"')
      .replace('"./frames.ts"', '"./frames.js"');
    const js = ts.transpileModule(text, {
      compilerOptions: {
        target: ts.ScriptTarget.ES2022,
        module: ts.ModuleKind.ESNext
      }
    }).outputText;
    fs.writeFileSync(path.join(output, name), js);
  }
  for (const service of selected) {
    buildSync({
      entryPoints: [service.file],
      outfile: path.join(output, `service-${service.name}.js`),
      bundle: true,
      format: "esm",
      platform: "browser",
      target: "es2022",
      minify: true,
      legalComments: "eof"
    });
  }
  fs.writeFileSync(
    path.join(output, "main.js"),
    `import {decode} from './format.js';\nimport {Runtime,mount} from './runtime.js';\n` +
      selected
        .map(
          (s, i) => `import {prepare as prepare${i}} from './service-${s.name}.js';\n`
        )
        .join("") +
      `const services=new Map([${selected.map((s, i) => `[${JSON.stringify(s.name)},prepare${i}()]`).join(",")}]);\n` +
      `addEventListener('pagehide',()=>{for(const s of services.values())s.dispose();});\n` +
      `const response=await fetch('./app.zx');\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nconst runtime=new Runtime(decode(await response.arrayBuffer()),{callService:(name,request)=>services.get(name)?.call(request)});\nruntime.start();\n${program.view >= 0 ? "mount(runtime);" : ""}\n`
  );
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html>\n<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Ziran</title><style>body{margin:0;font:16px sans-serif;color:white;background:#202020}p{margin:8px 0}button{padding:6px;background:#333;color:inherit;border:0}</style><body><script type="module" src="./main.js"></script></body></html>\n'
  );
}

try {
  const output = process.argv[2];
  if (!output) {
    throw Error("usage: build.ts BUILD_DIRECTORY");
  }
  buildWeb(decode(fs.readFileSync(path.join(output, "app.zx"))), output);
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
