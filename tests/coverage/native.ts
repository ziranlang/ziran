import fs from "node:fs";
import path from "node:path";

// These are standalone, host-free entry points. Compile the common runtime
// once per suite, then link each production emit-native program independently.
export function nativeCompiler(
  root: string,
  directory: string,
  run: (executable: string, args: string[]) => string,
  compiler = path.join(root, "build/ziran-compile"),
  includeDirectory = "src"
) {
  const makefile = fs.readFileSync(path.join(root, "Makefile"), "utf8");
  const core = [
    ...makefile.matchAll(/^ZX_(?:CORE|POSIX_HOST)\s*(?::=|\+=)\s*(.+)$/gm)
  ].flatMap((match) => match[1].trim().split(/\s+/));
  if (!core.length || core.some((file) => !/^src\/[\w/]+\.c$/.test(file))) {
    throw Error("Cannot resolve native ZX runtime sources");
  }
  const { cc, flags } = nativeFlags(includeDirectory);
  const runtime = path.join(directory, "runtime.o");
  run(cc, [...flags, "-r", "-nostdlib", ...core, "src/zx/execute.c", "-o", runtime]);
  return nativeLinker(directory, run, compiler, includeDirectory, runtime);
}

function nativeFlags(includeDirectory: string) {
  const cc = process.env.CC ?? "cc";
  const flags = [
    "-std=gnu11",
    "-O2",
    "-Wall",
    "-Wextra",
    "-DZIRAN_NATIVE",
    `-I${includeDirectory}`
  ];
  return { cc, flags };
}

// Each worker writes to its own directory and links the same frozen runtime.
export function nativeLinker(
  directory: string,
  run: (executable: string, args: string[]) => string,
  compiler: string,
  includeDirectory: string,
  runtime: string
) {
  const { cc, flags } = nativeFlags(includeDirectory);
  return (image: string) => {
    const source = path.join(directory, "program.c");
    const binary = path.join(directory, "program");
    run(compiler, ["emit-native", image, "-o", source]);
    run(cc, [...flags, source, runtime, "-lm", "-o", binary]);
    return binary;
  };
}
