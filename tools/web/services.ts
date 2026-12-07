import fs from "node:fs";
import path from "node:path";
import {fileURLToPath} from "node:url";
import {serviceNames, type ZxProgram} from "../../src/zx/format.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)),"../..");
export function webServices(program:ZxProgram) {
  return serviceNames(program).map(name => {
    const directory = path.join(root,"modules",name), manifest = path.join(directory,"service.json");
    const descriptor = JSON.parse(fs.readFileSync(manifest,"utf8"));
    if (typeof descriptor.web !== "string") throw Error(`host service ${name} has no web provider`);
    const file = fs.realpathSync(path.resolve(directory,descriptor.web));
    if (!file.startsWith(directory+path.sep) || !fs.statSync(file).isFile()) throw Error(`invalid service source: ${descriptor.web}`);
    return {name,file};
  });
}
