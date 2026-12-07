#!/usr/bin/env node
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { compile } from "../compiler/frontend.ts";
import { encode, decode, serviceNames } from "../zx/format.ts";
import { generate, root } from "../compiler/native.ts";
import { buildNative, buildWeb } from "../compiler/build.ts";
function run(command, args, options = {}) {
  const result = spawnSync(command, args, { stdio: "inherit", ...options });
  if (result.error) throw result.error;
  if (result.status !== 0)
    throw Error(`${command} exited with ${result.status ?? result.signal}`);
}
function load(input) {
  return input.endsWith(".zx")
    ? decode(fs.readFileSync(input))
    : compile(input);
}
function usage() {
  console.log(
    "usage: ziran check SOURCE\n       ziran run SOURCE|IMAGE.zx\n       ziran build SOURCE|IMAGE.zx [--target zx|native|web] [-o PATH]\n       ziran inspect IMAGE.zx",
  );
}
try {
  const [command, input, ...args] = process.argv.slice(2);
  if (!command || command === "--help") {
    usage();
    process.exit(0);
  }
  if (!input) throw Error("missing source or ZX image");
  let target = "zx",
    output;
  for (let i = 0; i < args.length; i++) {
    if (args[i] === "--target" && args[i + 1]) target = args[++i];
    else if (args[i] === "-o" && args[i + 1]) output = path.resolve(args[++i]);
    else throw Error(`unknown option ${args[i]}`);
  }
  if (!["check", "run", "build", "inspect"].includes(command))
    throw Error(`unknown command ${command}`);
  const p = load(path.resolve(input));
  if (command === "inspect") {
    console.log(
      JSON.stringify(
        {
          modules: p.modules.map((m) => ({
            id: p.strings[m.id],
            exports: m.exports.map((e) => ({
              name: p.strings[e.name],
              type: p.strings[e.signature],
            })),
          })),
          functions: p.functions.length,
          entry: p.entry,
          view: p.view,
          services: serviceNames(p),
        },
        null,
        2,
      ),
    );
  } else if (command === "check") {
    console.log(`${input}: types and supported constructs verified`);
  } else {
    generate();
    const base = path.basename(input).replace(/\.[^.]+$/, "");
    if (command === "run") {
      output = output ?? path.join(root, "build", `${base}.zx`);
      fs.mkdirSync(path.dirname(output), { recursive: true });
      fs.writeFileSync(output, encode(p));
      const bin = p.view >= 0 ? "build/ziran-ui" : "build/ziran-run";
      if (serviceNames(p).length) {
        const runner = path.join(root,"build",`${base}-host`);
        buildNative(p,runner,true);
        run(runner,[output]);
      } else {
        run("make", [bin], { cwd: root });
        run(path.join(root, bin), [output]);
      }
    } else if (target === "zx") {
      output ??= path.join(root, "build", `${base}.zx`);
      fs.mkdirSync(path.dirname(output), { recursive: true });
      fs.writeFileSync(output, encode(p));
      const declarations = (m) =>
        m.exports
          .map((e) => {
            const name = p.strings[e.name],
              type = p.strings[e.signature];
            return name === "default"
              ? `declare const _default: ${type};\nexport default _default;`
              : `export declare const ${name}: ${type};`;
          })
          .join("\n") + "\n";
      fs.writeFileSync(output + ".d.ts", declarations(p.modules[p.root]));
      console.log(output);
    } else if (target === "native") {
      output ??= path.join(root, "build", base);
      buildNative(p,output);
      console.log(output);
    } else if (target === "web") {
      output ??= path.join(root, "build", base + "-web");
      buildWeb(p, output);
      console.log(output);
    } else throw Error(`unsupported target ${target}`);
  }
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
