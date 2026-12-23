import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import { nativeBatch } from "../lua/native.ts";
import { inventory, version } from "./inventory.ts";
import { cases, type Observation } from "./cases.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const bridge = fs.readFileSync(new URL("bridge.c", import.meta.url), "utf8");

function probes(observations: Observation[], directory: string) {
  const module = JSON.stringify("./build/marked.zx");
  const ts = [`import {print} from "ziran";\nimport * as m from ${module};`];
  const lua = [
    `local m = require(${module})`,
    `local iohelper = require("./iohelper.c")`
  ];
  const c = [bridge, `#define MARKED(name) zxv_import(${module},#name)`];
  ts.push(
    "function hookMode(hooks:any,block:boolean){hooks.block=block;return hooks;}"
  );
  lua.push("local function hookMode(hooks,block) hooks.block=block return hooks end");
  const sequence: string[] = [];
  // Compile the same parse/lex operation once for the entire corpus. Keep a
  // distinct comparison for each result, even when two inputs are identical.
  const operations = new Map<string, Observation>();
  for (const item of observations) {
    if (item.document) {
      operations.set(item.feature, item);
    }
  }
  const body = [...operations.values()].map((item) => item.expression);
  ts.push(
    `function documentCase(source:string){${body.map((e) => `print(JSON.stringify([${e.ts}]));`).join("\n")}}`
  );
  c.push(
    `static void document_case(zx_value source){${body.map((e) => `emit(${e.c});`).join("\n")}}`
  );
  lua.push(
    `local function documentCase(source)\n${body.map((e) => `iohelper.emit(${e.lua})`).join("\n")}\nend`
  );
  for (let i = 0; i < observations.length; i += 20) {
    const name = "batch" + i;
    sequence.push(name + "();");
    ts.push(`function ${name}(){`);
    c.push(`static void ${name}(void){`);
    lua.push(`local function ${name}()`);
    for (const { expression: e, feature, document } of observations.slice(i, i + 20)) {
      if (document) {
        if (feature === operations.keys().next().value) {
          ts.push(`documentCase(${document.ts});`);
          c.push(`document_case(${document.c});`);
          lua.push(`documentCase(${document.lua})`);
        }
        continue;
      }
      const async = feature === "options.async";
      ts.push(
        async
          ? `(${e.ts}).then((value:any)=>print(JSON.stringify([value])));`
          : `print(JSON.stringify([${e.ts}]));`
      );
      lua.push(`iohelper.${async ? "emit_async" : "emit"}(${e.lua})`);
      c.push(`${async ? "emit_async" : "emit"}(${e.c});`);
    }
    lua.push(`end\n${name}()`);
    ts.push("}");
    c.push("}");
  }
  ts.push(`export function main(){${sequence.join("\n")}}`);
  c.push(`int main(void){${sequence.join("\n")}return 0;}`);
  fs.writeFileSync(path.join(directory, "iohelper.c"), bridge);
  return { ts: ts.join("\n"), lua: lua.join("\n"), c: c.join("\n") };
}

export async function marked(
  reference: unknown,
  scratch: string,
  env: NodeJS.ProcessEnv
) {
  const manifest = inventory();
  if (!isDeepStrictEqual(reference, manifest)) {
    throw Error("Marked inventory does not match the pinned package");
  }
  const observations = await cases();
  const features = new Set(observations.map((o) => o.feature));
  const missing = manifest.features.filter((f) => !features.has(f.id));
  if (missing.length || features.size !== manifest.features.length) {
    throw Error(`Marked inventory mismatch: ${missing.map((x) => x.id).join(", ")}`);
  }
  const directory = path.join(scratch, "marked");
  fs.mkdirSync(directory);
  const sources = probes(observations, directory);
  fs.writeFileSync(
    path.join(directory, "ziran.toml"),
    "[entries]\n" +
      Object.keys(sources)
        .map((ext) => `probe_${ext} = "probe_${ext}.${ext}"`)
        .join("\n") +
      "\n"
  );
  const run = (command: string, args: string[]) =>
    execFileSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 180000,
      maxBuffer: 16 * 1024 * 1024
    });
  const results: Record<string, unknown[]> = {};
  function read(key: string, text: string) {
    const lines = text.trimEnd().split("\n");
    if (lines.length !== observations.length) {
      throw Error(
        `${key} returned ${lines.length} of ${observations.length} observations`
      );
    }
    results[key] = lines.map((line) => JSON.parse(line)[0]);
  }
  run("./ziran", [
    "build",
    "modules/marked/marked.c",
    "--target",
    "zx",
    "-o",
    path.join(directory, "build", "marked.zx")
  ]);
  const images: Record<string, string> = {};
  for (const [ext, contents] of Object.entries(sources)) {
    const source = path.join(directory, `probe_${ext}.${ext}`);
    fs.writeFileSync(source, contents);
    const image = path.join(directory, `probe_${ext}.zx`);
    run("./ziran", ["encode", source, "-o", image]);
    images[ext] = image;
    read(`${ext}-zx`, run("./ziran", ["run", image]));
  }
  // Each image needs its own entry point, and Lua needs its native provider.
  // The shared coverage harness links them once, then runs isolated processes.
  // Optimizing thousands of literal probe arguments dominates compilation.
  const binary = nativeBatch(Object.values(images), directory, "-O0");
  for (const [index, ext] of Object.keys(images).entries()) {
    read(`${ext}-native`, run(binary, [String(index)]));
  }
  return observations.map(({ feature, name, expected }, i) => {
    const backends: Record<string, string> = {},
      errors: string[] = [];
    for (const [key, values] of Object.entries(results)) {
      const match = isDeepStrictEqual(values[i], expected);
      backends[key] = match ? "pass" : "fail";
      if (!match) {
        errors.push(`${key} received ${JSON.stringify(values[i])}`);
      }
    }
    const detail = errors.length
      ? `Expected ${JSON.stringify(expected)}, ${errors.join(", ")}`
      : `Marked ${version} ${feature} ${name}`;
    return {
      id: `marked.${feature}.${name}`,
      feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      detail
    };
  });
}
