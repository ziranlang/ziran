import fs from "node:fs";
import path from "node:path";
import {fileURLToPath} from "node:url";
import {decode, serviceNames, type ZxProgram} from "../zx/format.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)),"../..");
export function services(program:ZxProgram, target:"native" | "android" | "web") {
  return serviceNames(program).map(name => {
    const directory = path.join(root,"modules",name), manifest = path.join(directory,"service.json");
    if (!fs.existsSync(manifest)) throw Error(`host service ${name} has no ${target} provider`);
    const descriptor = JSON.parse(fs.readFileSync(manifest,"utf8")), provider = descriptor[target];
    if (!provider) throw Error(`host service ${name} has no ${target} provider`);
    if (!/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(descriptor.prepare)) throw Error(`invalid service initializer: ${manifest}`);
    const file = (relative:string) => {
      const result = path.resolve(directory,relative);
      if (!result.startsWith(directory+path.sep) || !fs.statSync(result).isFile()) throw Error(`invalid service source: ${relative}`);
      return result;
    };
    return {name,prepare:descriptor.prepare,
      sources:target === "web" ? [] : (provider.sources ?? []).map(file),
      packages:provider.packages ?? [], java:(provider.java ?? []).map(file),
      permissions:provider.permissions ?? [], web:target === "web" ? file(provider) : undefined};
  });
}
export function prepareServices(program:ZxProgram, target:"native" | "android", output:string) {
  const selected = services(program,target);
  fs.mkdirSync(path.dirname(output),{recursive:true});
  fs.writeFileSync(output,
    '#include "zx/runtime.h"\n'+selected.map(s => `void ${s.prepare}(ZxRuntime *, void *);\n`).join("")+
    'static inline void zx_prepare_services(ZxRuntime *r, void *platform) {\n(void)r; (void)platform;\n'+
    selected.map(s => `${s.prepare}(r,platform);\n`).join("")+'}\n#define ZIRAN_PREPARE_SERVICES zx_prepare_services\n');
  return selected;
}
// Android's shell driver consumes generated source lists, never maintained JS.
if (process.argv[1] === fileURLToPath(import.meta.url)) {
  try {
    const [, , image, directory] = process.argv;
    if (!image || !directory) throw Error("usage: services.ts IMAGE.zx BUILD_DIRECTORY");
    const p = decode(fs.readFileSync(image));
    const selected = prepareServices(p,"android",path.join(directory,"services.h"));
    const sources = selected.length ? [path.join(root,"modules/host/services.c"),...selected.flatMap(s => s.sources)] : [];
    fs.writeFileSync(path.join(directory,"services.sources"),sources.join("\n")+(sources.length ? "\n" : ""));
    fs.writeFileSync(path.join(directory,"services.java"),selected.flatMap(s => s.java).join("\n")+"\n");
    fs.writeFileSync(path.join(directory,"services.permissions"),[...new Set(selected.flatMap(s => s.permissions))].join("\n"));
  } catch (error) { console.error(error.message); process.exitCode = 1; }
}
