import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

export interface NativeBuild {
  initializers: string[];
  sources: string[];
  includes: string[];
  ports: string[];
}

export const nativeArtifacts = ["native.js", "native-module.mjs", "native-module.wasm"];

export function buildNatives(root: string, output: string, natives: NativeBuild) {
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-native-"));
  try {
    const ports = [...new Set(natives.ports)].map((name) => {
      if (!/^[a-z0-9_]+$/.test(name)) {
        throw Error(`invalid Emscripten port: ${name}`);
      }
      return `--use-port=${name}`;
    });
    const register = path.join(scratch, "register.c");
    const declare = natives.initializers.map((name) => {
      if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(name)) {
        throw Error(`invalid native registration function: ${name}`);
      }
      return `void ${name}(ZxRuntime *, void *);\n`;
    });
    fs.writeFileSync(
      register,
      '#include "zx/runtime.h"\n' +
        declare.join("") +
        "void zx_web_register(ZxRuntime *r) {\n" +
        natives.initializers.map((name) => `  ${name}(r, NULL);\n`).join("") +
        "}\n"
    );
    const core = [
      "value",
      "native",
      "table",
      "lua",
      "protect",
      "number",
      "load",
      "json",
      "resources",
      "execute",
      "apps"
    ].map((name) => path.join(root, `src/zx/${name}.c`));
    execFileSync(
      process.env.EMCC || "emcc",
      [
        "-std=gnu11",
        "-O2",
        "-Wall",
        "-Wextra",
        "--no-entry",
        "-fwasm-exceptions",
        "-sSUPPORT_LONGJMP=wasm",
        "-sMODULARIZE=1",
        "-sEXPORT_ES6=1",
        "-sENVIRONMENT=web,node",
        "-sALLOW_MEMORY_GROWTH=1",
        "-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU16,HEAPU32",
        "-sINCOMING_MODULE_JS_API=wasmBinary",
        "-I",
        path.join(root, "src"),
        ...natives.includes.flatMap((directory) => ["-iquote", directory]),
        ...core,
        path.join(root, "src/platform/web/native.c"),
        register,
        ...new Set(natives.sources),
        ...ports,
        "-o",
        path.join(output, "native-module.mjs")
      ],
      { stdio: "inherit" }
    );
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}
