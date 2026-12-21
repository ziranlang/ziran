import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");

// Give each image a private copy of the compiled host and its global bindings.
// Every invocation still starts a separate process and calls exactly one entry.
export function nativeBatch(
  images: string[],
  directory: string,
  optimization: "-O0" | "-O2" = "-O2"
) {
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
  // The io and os families reach the C library through the host natives.
  const host = JSON.parse(
    fs.readFileSync(path.join(root, "modules/host/native.json"), "utf8")
  );
  if (!/^[A-Za-z_]\w*$/.test(host.register)) {
    throw Error("invalid host native registration function");
  }
  const cc = process.env.CC ?? "cc";
  const flags = [
    "-std=gnu11",
    optimization,
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    "-Isrc"
  ];
  const main = path.join(directory, "native-main.c");
  fs.writeFileSync(
    main,
    '#include "zx/runtime.h"\n' +
      `void ${descriptor.register}(ZxRuntime *, void *);\n` +
      `void ${host.register}(ZxRuntime *, void *);\n` +
      "static void coverage_prepare(ZxRuntime *r, void *platform) {\n" +
      `  ${descriptor.register}(r, platform);\n  ${host.register}(r, platform);\n}\n` +
      "#define ZIRAN_PREPARE_SERVICES coverage_prepare\n" +
      '#include "zx/compiled_main.c"\n'
  );
  const hostObject = path.join(directory, "native-host.o");
  command(cc, [
    ...flags,
    "-r",
    "-nostdlib",
    "src/zx/compiled.c",
    main,
    "-o",
    hostObject
  ]);
  const ir = path.join(directory, "native.ll");
  const program = path.join(directory, "native-program.o");
  const combined = path.join(directory, "native-combined.o");
  const objects: string[] = [];
  for (const [index, image] of images.entries()) {
    command(path.join(root, "build/ziran-compile"), ["emit-native", image, "-o", ir]);
    command("clang", ["-c", "-O2", "-Wno-override-module", ir, "-o", program]);
    // Resolve host-to-image references before localizing all definitions except
    // the entry. Undefined references still resolve against the common runtime.
    command(cc, ["-r", "-nostdlib", program, hostObject, "-o", combined]);
    const entry = `coverage_entry_${index}`;
    const object = path.join(directory, `native-${index}.o`);
    command("objcopy", [
      "--redefine-sym",
      `main=${entry}`,
      "--keep-global-symbol",
      entry,
      combined,
      object
    ]);
    objects.push(object);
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
  command(cc, [
    ...flags,
    dispatch,
    ...objects,
    ...core,
    "src/zx/execute.c",
    ...luaSources.map((source) => path.resolve(root, "src/zx/lua", source)),
    "-Imodules/host",
    ...host.sources.map((source: string) => path.resolve(root, "modules/host", source)),
    "-lm",
    "-o",
    binary
  ]);
  for (const file of [dispatch, main, hostObject, ir, program, combined, ...objects]) {
    fs.rmSync(file, { force: true });
  }
  return binary;
}
