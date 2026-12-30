import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { threadId } from "node:worker_threads";

// These are standalone, host-free entry points. Compile the common runtime
// once per suite, then link each production emit-native program independently.
export function nativeCompiler(
  root: string,
  directory: string,
  run: (executable: string, args: string[]) => string,
  compiler = path.join(root, "build/ziran-compile"),
  includeDirectory = "src"
) {
  const { cc, flags } = nativeFlags(includeDirectory);
  const runtime = path.join(directory, "runtime.o");
  const sources = prepareNativeSources(root, directory, run);
  run(cc, [...flags, "-r", "-nostdlib", ...sources, "-o", runtime]);
  return nativeLinker(directory, run, compiler, includeDirectory, runtime);
}

function prepareNativeSources(
  root: string,
  directory: string,
  run: (executable: string, args: string[]) => string
) {
  // The SDK composes these lists from the runner and runtime makefiles.
  const core = run("make", [
    "-s",
    "--no-print-directory",
    "-C",
    root,
    "--eval=coverage-native-sources:;@echo $(ZX_CORE) $(ZX_JSON_HOST) $(ZX_POSIX_HOST)",
    "coverage-native-sources"
  ])
    .trim()
    .split(/\s+/);
  if (!core.length || core.some((file) => !/^(?:src|modules)\/[\w/]+\.c$/.test(file))) {
    throw Error("Cannot resolve native ZX runtime sources");
  }
  // One frozen runtime can have multiple service registrations. Snapshot the
  // entry source now and compile it with each linker's registration below.
  fs.copyFileSync(
    path.join(root, "src/zx/compiled_main.c"),
    path.join(directory, "compiled_main.c")
  );
  // The entry includes the timers of programs without a window.
  fs.mkdirSync(path.join(directory, "zx/ui"), { recursive: true });
  fs.copyFileSync(
    path.join(root, "src/zx/ui/timers.c"),
    path.join(directory, "zx/ui/timers.c")
  );
  return [...core, "src/zx/execute.c", "src/zx/compiled.c"];
}

// Preprocess with the production flags while the suite checks its source
// hashes. Compiling the resulting .i files needs no further checkout reads.
export function freezeNativeRuntime(
  root: string,
  directory: string,
  run: (executable: string, args: string[]) => string,
  includeDirectory: string,
  extraSources: string[] = [],
  extraFlags: string[] = []
) {
  const { cc, flags } = nativeFlags(includeDirectory);
  flags.push(...extraFlags);
  const sources = prepareNativeSources(root, directory, run);
  const units = [...new Set([...sources, ...extraSources])].map((file, index) => {
    const output = path.join(directory, `runtime-${index}.i`);
    run(cc, [...flags, "-E", file, "-o", output]);
    return output;
  });
  return () => {
    const runtime = path.join(directory, "runtime.o");
    run(cc, [...flags, "-r", "-nostdlib", ...units, "-o", runtime]);
    return runtime;
  };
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
  runtime: string,
  prepareServices?: string,
  libraries: string[] = [],
  htmlProvider = false
) {
  const { cc, flags } = nativeFlags(includeDirectory);
  const runtimeDirectory = path.dirname(runtime);
  let main = path.join(runtimeDirectory, "compiled_main.c");
  if (prepareServices) {
    if (!/^[A-Za-z_]\w*$/.test(prepareServices)) {
      throw Error("Invalid native registration function");
    }
    main = path.join(directory, `main-${prepareServices}.c`);
    fs.writeFileSync(
      main,
      '#include "zx/runtime.h"\n' +
        `void ${prepareServices}(ZxRuntime *, void *);\n` +
        `#define ZIRAN_PREPARE_SERVICES ${prepareServices}\n` +
        '#include "compiled_main.c"\n'
    );
  }
  const entry = path.join(
    directory,
    htmlProvider ? "main-html.o" : path.basename(main, ".c") + ".o"
  );
  if (htmlProvider) {
    flags.push("-DZIRAN_HTML_PROVIDER");
    libraries = [
      ...libraries,
      "-Wl,--export-dynamic",
      "-Wl,-rpath,$ORIGIN",
      `-L${runtimeDirectory}`,
      "-l:zx-html.so"
    ];
  }
  run(cc, [
    ...flags,
    `-I${runtimeDirectory}`,
    `-I${includeDirectory}/zx`,
    `-I${includeDirectory}/zx/ui`,
    "-c",
    main,
    "-o",
    entry
  ]);
  const cache = path.join(runtimeDirectory, "native-units");
  fs.mkdirSync(cache, { recursive: true });
  return (image: string) => {
    const binary = path.join(directory, "program");
    const objects = compileUnits(image, directory, cache, compiler, run);
    run(cc, [...flags, ...objects, entry, runtime, ...libraries, "-lm", "-o", binary]);
    return binary;
  };
}

// Compiles IMAGE as `ziran build` does, one unit for each module. The libraries give the
// same units in many programs, so CACHE keeps their objects by content.
function compileUnits(
  image: string,
  directory: string,
  cache: string,
  compiler: string,
  run: (executable: string, args: string[]) => string
) {
  const units = path.join(directory, "units");
  fs.rmSync(units, { recursive: true, force: true });
  fs.mkdirSync(units);
  run(compiler, ["emit-native", image, "--units", "-o", units]);
  const compile = (unit: string, object: string) =>
    run("clang", ["-c", "-O2", "-Wno-override-module", unit, "-o", object]);
  const names = fs
    .readFileSync(path.join(units, "units.list"), "utf8")
    .trim()
    .split("\n");
  const objects = names
    .filter((name) => name.startsWith("module-"))
    .map((name) => {
      const unit = path.join(units, name);
      const digest = createHash("sha256").update(fs.readFileSync(unit)).digest("hex");
      const object = path.join(cache, digest + ".o");
      if (!fs.existsSync(object)) {
        // Beside the object, for UNITS can be on another file system.
        const staged = `${object}.${process.pid}-${threadId}`;
        compile(unit, staged);
        fs.renameSync(staged, object);
      }
      return object;
    });
  // The numbers that join the units belong to this program only.
  const own = path.join(units, "program.ll");
  const lines = new Set<string>();
  const header = /^(source_filename|%Value = type|!)/;
  const text = names
    .filter((name) => name.startsWith("bindings-"))
    .flatMap((name) => fs.readFileSync(path.join(units, name), "utf8").split("\n"))
    .filter((line) => !header.test(line) || (!lines.has(line) && lines.add(line)))
    .filter((line) => !line.startsWith("source_filename"));
  fs.writeFileSync(own, text.join("\n"));
  for (const name of ["program.ll", "app.ll"]) {
    const object = path.join(units, name + ".o");
    compile(path.join(units, name), object);
    objects.push(object);
  }
  return objects;
}
