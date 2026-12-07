#!/usr/bin/env node
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { spawnSync } from "node:child_process";
import { compile } from "../compiler/frontend.ts";
import { encode, decode } from "../zx/format.ts";
import { emitC, usesElement, generate, root } from "../compiler/native.ts";
import ts from "typescript";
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
      run("make", [bin], { cwd: root });
      run(path.join(root, bin), [output]);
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
      fs.mkdirSync(path.dirname(output), { recursive: true });
      const source = output + ".c";
      fs.writeFileSync(source, emitC(p));
      const sources = ["src/zx/value.c", "src/zx/load.c", "src/zx/json.c", "src/zx/resources.c", "src/platform/posix/host.c", "src/platform/posix/documents.c"];
      const flags = [];
      if (p.view >= 0) {
        sources.push(
          "src/zx/ui.c",
          "src/zx/events.c",
          "src/ui/text_input.c",
          "src/ui/text_layout.c",
          "src/ui/select.c",
          "src/ui/bounds.c",
          "src/ui/dialog.c",
          "src/ui/svg.c",
          "src/platform/x11/text_field.c",
          "src/layout.c",
          "src/accessibility.c",
          "src/platform/x11/platform.c",
          "src/platform/x11/clipboard.c",
          "tools/pack/css.c",
          "src/platform/posix/zx_data.c",
          "src/platform/posix/data.c",
          "src/module.c",
        );
        const packages = ["xft","xrender"];
        if(usesElement(p,"svg")) {
          sources.push("modules/graphics/cairo_x11.c");packages.push("cairo-xlib");
        }
        if (p.resources?.some(resource => resource.mime.startsWith("image/"))) {
          sources.push("src/platform/x11/images.c");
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
          "-DZIRAN_NATIVE",
          "-Isrc",
          "-Ibuild/zx",
          source,
          ...sources.map((s) => path.join(root, s)),
          "-lm",
          ...flags,
          "-o",
          output,
        ],
        { cwd: root },
      );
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

export function buildWeb(program, output) {
  fs.mkdirSync(output, { recursive: true });
  fs.writeFileSync(path.join(output, "app.zx"), encode(program));
  for (const [source, name] of [
    ["src/zx/format.ts", "format.js"],
    ["src/platform/web/runtime.ts", "runtime.js"],
    ["src/platform/web/images.ts", "images.js"],
    ["src/platform/web/dialog.ts", "dialog.js"],
  ]) {
    const text = fs
      .readFileSync(path.join(root, source), "utf8")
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
    `import {decode} from './format.js';\nimport {Runtime,mount} from './runtime.js';\nconst response=await fetch('./app.zx');\nif(!response.ok)throw Error('Cannot load ZX image: '+response.status);\nconst runtime=new Runtime(decode(await response.arrayBuffer()));\nruntime.start();\n${program.view >= 0 ? "mount(runtime);" : ""}\n`,
  );
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html>\n<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Ziran</title><style>body{margin:0;font:16px sans-serif;color:white;background:#202020}p{margin:8px 0}button{padding:6px;background:#333;color:inherit;border:0}</style><body><script type="module" src="./main.js"></script></body></html>\n',
  );
}
