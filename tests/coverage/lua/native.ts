import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");

// Keep each production-generated entry and its embedded image intact. Only its
// entry/binding symbol names change, so many fixtures can share one runtime link.
// Every invocation still starts a separate process and calls exactly one entry.
export function nativeBatch(
  images: string[],
  directory: string,
  optimization: "-O0" | "-O2" = "-O2"
) {
  const sources: string[] = [];
  function command(executable: string, args: string[]) {
    const result = spawnSync(executable, args, {
      cwd: root,
      encoding: "utf8",
      timeout: 600000,
      maxBuffer: 16 * 1024 * 1024
    });
    if (result.error || result.status !== 0) {
      throw (
        result.error ??
        Error(result.stderr || `native batch build exited ${result.status}`)
      );
    }
    return result.stdout;
  }
  const descriptor = JSON.parse(
    fs.readFileSync(path.join(root, "src/zx/lua/native.json"), "utf8")
  );
  if (!/^[A-Za-z_]\w*$/.test(descriptor.register)) {
    throw Error("invalid Lua native registration function");
  }
  for (const [index, image] of images.entries()) {
    const output = path.join(directory, `native-${index}.c`);
    const generated = command(path.join(root, "build/ziran-compile"), [
      "emit-native",
      image
    ]);
    fs.writeFileSync(
      output,
      '#include "zx/runtime.h"\n' +
        `void ${descriptor.register}(ZxRuntime *, void *);\n` +
        `#define main coverage_entry_${index}\n` +
        `#define zx_native_bind coverage_bind_${index}\n` +
        `#define ZIRAN_PREPARE_SERVICES ${descriptor.register}\n` +
        generated
    );
    sources.push(output);
  }
  const dispatch = path.join(directory, "native-dispatch.c");
  fs.writeFileSync(
    dispatch,
    "#include <stdlib.h>\n#include <string.h>\n" +
      images.map((_, i) => `int coverage_entry_${i}(void);`).join("\n") +
      "\nint main(int argc, char **argv) {\n  if (argc != 2) return 2;\n" +
      images
        .map((_, i) => `  if (!strcmp(argv[1], "${i}")) return coverage_entry_${i}();`)
        .join("\n") +
      "\n  return 2;\n}\n"
  );
  // The checked-in Makefile supplies the same core used by the production host.
  const makefile = fs.readFileSync(path.join(root, "Makefile"), "utf8");
  const core = [
    ...makefile.matchAll(/^ZX_(?:CORE|POSIX_HOST)\s*(?::=|\+=)\s*(.+)$/gm)
  ].flatMap((match) => match[1].trim().split(/\s+/));
  if (!core.length || core.some((source) => !/^src\/[\w/]+\.c$/.test(source))) {
    throw Error("cannot resolve the production native runtime sources");
  }
  const provider = descriptor.native;
  const luaSources: string[] = [...provider.sources, ...provider.load.sources];
  const binary = path.join(directory, "lua-native");
  command(process.env.CC ?? "cc", [
    "-std=gnu11",
    optimization,
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    "-Isrc",
    dispatch,
    ...sources,
    ...core,
    "src/zx/execute.c",
    ...luaSources.map((source) => path.resolve(root, "src/zx/lua", source)),
    "-lm",
    "-o",
    binary
  ]);
  for (const source of [dispatch, ...sources]) {
    fs.unlinkSync(source);
  }
  return binary;
}
