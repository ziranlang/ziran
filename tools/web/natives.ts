import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { fileURLToPath } from "node:url";
import { transformSync } from "esbuild";
import { finishedEngine } from "./engines.ts";
import { zoneFiles } from "./zoneinfo.ts";
import {
  compileObjects,
  compilerVersion,
  dependencyRules,
  hostCache,
  type Kept,
  IncludeDirectories
} from "./host-cache.ts";
import { join, TABLE_BASES } from "./parts.ts";

export interface PreparedNative {
  identity: string;
  sources: string[];
  files: [string, number, Uint8Array][];
}

export class PreviewInputs extends Set<string> {
  prepared?: PreparedNative;
  native?: Pick<PreparedNative, "identity" | "sources">;
  readonly generated = new Map<string, bigint>();
  readonly includeDirectories = new IncludeDirectories();
  /** The compiler's own files, which are inputs but not sources. */
  readonly tools = new Set<string>();
}

export interface NativeBuild {
  initializers: string[];
  sources: string[];
  includes: string[];
  ports: string[];
  features?: string[];
  engine?: string[];
  libraries?: string[];
  files?: { source: string; path: string }[];
}

// The compiler writes the functions a package or project lists in
// compiled-functions.txt as LLVM units, bound to this exact image.
export function compiledUnits(directory: string) {
  const list = path.join(directory, "units.list");
  return fs.existsSync(list)
    ? fs
        .readFileSync(list, "utf8")
        .trim()
        .split("\n")
        .map((name) => path.join(directory, name))
    : [];
}

const viewSources = [
  "src/zx/scene3d_values.c",
  "src/zx/ui/host.c",
  "src/zx/ui/properties.c",
  "src/zx/ui/tree.c",
  "src/zx/ui/input.c",
  "src/zx/ui/controls.c",
  "src/zx/ui/click.c",
  "src/zx/ui/text.c",
  "src/zx/ui/pointer.c",
  "src/zx/ui/view.c",
  "src/zx/ui/pan.c",
  "src/zx/ui/scroll_rules.c",
  "src/zx/ui/touch.c",
  "src/zx/ui/motion.c",
  "src/zx/ui/ahead.c",
  "src/zx/ui/hover.c",
  "src/zx/frames.c",
  "src/zx/events.c",
  "src/zx/styles.c",
  "src/ui/text_input.c",
  "src/ui/text_layout.c",
  "src/ui/text_field.c",
  "src/ui/bidi.c",
  "src/ui/masks.c",
  "src/ui/select.c",
  "src/ui/choice.c",
  "src/ui/selection.c",
  "src/ui/range.c",
  "src/ui/fields.c",
  "src/ui/range_values.c",
  "src/ui/labels.c",
  "src/ui/bounds.c",
  "src/ui/scroll.c",
  "src/ui/glide.c",
  "src/ui/popover.c",
  "src/ui/tree.c",
  "src/ui/dialog.c",
  "src/ui/pointer.c",
  "src/ui/gauge.c",
  "src/ui/damage.c",
  "src/ui/layout/box.c",
  "src/ui/layout/scene.c",
  "src/ui/layout/text.c",
  "src/ui/layout/flex.c",
  "src/ui/layout/flex_column.c",
  "src/ui/layout/grid.c",
  "src/ui/layout/scroll.c",
  "src/ui/layout/overlays.c",
  "src/ui/layout/controls.c",
  "src/ui/layout/images.c",
  "src/ui/layout/node.c",
  "src/ui/layout/transform.c",
  "src/ui/svg.c",
  "src/ui/svg_path.c",
  "src/ui/scene3d.c",
  "src/ui/scene3d_layout.c",
  "src/ui/scene3d_geometry.c",
  "src/ui/scene3d_math.c",
  "src/ui/scene3d_color.c",
  "src/accessibility.c",
  "src/ui/css/stylesheet.c",
  "src/ui/css/computed.c",
  "src/ui/css/selectors.c",
  "src/ui/css/values.c",
  "src/ui/css/declarations.c",
  "src/ui/css/typography.c",
  "src/ui/css/shadows.c",
  "src/ui/css/media.c",
  "src/ui/css/motion.c",
  "src/ui/css/motion_spec.c",
  "src/ui/css/motion_values.c",
  "src/ui/css/numeric.c",
  "src/ui/css/syntax.c",
  "src/ui/css/logical.c",
  "src/ui/css/color.c",
  "src/ui/css/effect.c",
  "src/ui/css/supports.c",
  "src/ui/css/gradient.c",
  "src/ui/css/grid.c",
  "src/ui/css/grid_values.c",
  "src/ui/css/tree_selectors.c",
  "src/ui/css/border.c",
  "src/ui/css/corner.c",
  "src/ui/css/background.c",
  "src/ui/css/font.c",
  "src/ui/css/outline.c",
  "src/ui/css/shadow_values.c",
  "src/ui/css/text_decoration.c",
  "src/platform/gpu/scene.c",
  "src/platform/gpu/pictures.c",
  "src/platform/gpu/renderer.c",
  "src/platform/gpu/three_snapshot.c",
  "src/platform/web/gpu.c",
  "src/platform/web/gpu_capture.c",
  "src/platform/web/gpu_images.c",
  "src/platform/web/ui.c",
  "src/platform/web/semantics.c",
  "src/platform/web/inspect.c"
];

export function webViewSources(root: string) {
  return viewSources.map((file) => path.join(root, file));
}

export function webViewLibraries(root: string) {
  return [path.join(root, "src/platform/web/gpu-library.js")];
}

const deriveWorker = "native-derive-worker.js";
export const nativeArtifacts = [
  "native.js",
  "native-module.mjs",
  "native-module.wasm",
  "native-module.data",
  "native-cairo-licenses.txt",
  "native-avif-licenses.txt",
  "native-theora-licenses.txt",
  deriveWorker
];

function executable(command: string) {
  const paths = command.includes("/")
    ? [path.resolve(command)]
    : (process.env.PATH ?? "/usr/bin:/bin")
        .split(path.delimiter)
        .map((dir) => path.resolve(dir, command));
  return paths.find((file) => {
    try {
      fs.accessSync(file, fs.constants.X_OK);
      return fs.statSync(file).isFile();
    } catch (error) {
      if (
        !["ENOENT", "ENOTDIR", "EACCES"].includes(
          (error as NodeJS.ErrnoException).code ?? ""
        )
      ) {
        throw error;
      }
      return false;
    }
  });
}

function compilerInputs(command: string) {
  const files = new Set([command]);
  let directory = path.dirname(fs.realpathSync(command));
  // A logging wrapper may forward to an installed SDK. Follow a simple final
  // exec only, without evaluating shell code. Probe opaque drivers every time.
  if (
    !fs.existsSync(path.join(directory, "emcc.py")) &&
    fs.statSync(command).size < 65536
  ) {
    const line = fs.readFileSync(command, "utf8").trimEnd().split("\n").at(-1);
    const match = line?.match(
      /^exec (?:"\$([A-Za-z_]\w*)"|"([^"$`]+)"|([\w./+-]+)) "\$@"$/
    );
    const target = match && (match[1] ? process.env[match[1]] : match[2] || match[3]);
    const driver = target && executable(target);
    if (driver) {
      files.add(driver);
      directory = path.dirname(fs.realpathSync(driver));
    }
  }
  for (const name of [
    "emcc.py",
    "emscripten-version.txt",
    "emscripten-revision.txt",
    "tools/config.py",
    "tools/cmdline.py",
    "tools/utils.py"
  ]) {
    const file = path.join(directory, name);
    if (fs.existsSync(file)) {
      files.add(file);
    }
  }
  const config = process.env.EM_CONFIG;
  const configs =
    config !== undefined
      ? [path.resolve(config.replace(/^~\//, os.homedir() + "/"))]
      : [directory, path.resolve(directory, "../.."), os.homedir()].map((dir) =>
          path.join(dir, ".emscripten")
        );
  const active = configs.find((file) =>
    fs.statSync(file, { throwIfNoEntry: false })?.isFile()
  );
  if (active) {
    files.add(active);
  }
  const environment = Object.keys(process.env)
    .filter((key) => /^(EM_|EMCC_|EMSDK|PATH$|CPATH$|C_INCLUDE_PATH$)/.test(key))
    .sort()
    .map((key) => [key, process.env[key]]);
  const hash = createHash("sha256").update(JSON.stringify(environment));
  for (const file of files) {
    const stat = fs.statSync(file, { bigint: true });
    hash.update(
      JSON.stringify([
        file,
        fs.realpathSync(file),
        String(stat.ctimeNs),
        String(stat.size)
      ])
    );
    if (stat.size < 1048576n) {
      hash.update(fs.readFileSync(file));
    }
  }
  // Source checkouts derive their version from live Git state.
  const reusable =
    files.has(path.join(directory, "emcc.py")) &&
    files.has(path.join(directory, "emscripten-version.txt")) &&
    !fs.existsSync(path.join(directory, ".git")) &&
    (config === undefined || !!active);
  return { files, identity: hash.digest("hex"), reusable };
}

export function emscriptenCompiler(reason = "") {
  const candidates = process.env.EMCC
    ? [process.env.EMCC]
    : ["emcc", path.join(os.homedir(), "emsdk/upstream/emscripten/emcc")];
  for (const candidate of candidates) {
    const command = executable(candidate);
    if (!command) {
      continue;
    }
    const { files, identity, reusable } = compilerInputs(command);
    const version = compilerVersion(command, identity, reusable);
    return { command, version, identity, files };
  }
  throw Error(
    `Emscripten compiler not found: ${candidates.join(", ")}. ${reason && reason + ". "}` +
      "Compiling the full ZX engine or C modules for the web needs it. " +
      "Set EMCC to the emcc executable (ziran.emcc in VS Code)."
  );
}

/** Links an engine that can be cut. SCRIPT is the output, and its .wasm lies beside it. */
export function linkParts(
  run: (...list: string[]) => void,
  options: string[],
  script: string,
  scratch: string
) {
  const wasm = script.replace(/\.\w+$/, ".wasm");
  const [first, second] = TABLE_BASES.map((base, i) => {
    const output = i ? path.join(scratch, path.basename(script)) : script;
    run(...options, "--emit-symbol-map", `-Wl,--table-base=${base}`, "-o", output);
    return fs.readFileSync(i ? path.join(scratch, path.basename(wasm)) : wasm);
  });
  const symbols = script + ".symbols";
  fs.writeFileSync(wasm, join(first, second, fs.readFileSync(symbols, "utf8")));
  fs.rmSync(symbols);
}

export function buildNatives(
  root: string,
  output: string,
  natives: NativeBuild,
  inputs?: PreviewInputs,
  compiled: string[] = [],
  ahead = false,
  kept: Kept = {}
) {
  // Re-resolve providers before reusing the native part of a preview. A
  // service manifest can change the link even when the app is unchanged.
  const prepared = inputs?.prepared;
  if (prepared && prepared.identity === JSON.stringify(natives)) {
    for (const [name, mode, contents] of prepared.files) {
      if (nativeArtifacts.includes(name)) {
        fs.writeFileSync(path.join(output, name), contents, { mode, flag: "wx" });
      }
    }
    for (const source of prepared.sources) {
      inputs.add(source);
    }
    return;
  }
  const reason = ahead
    ? "ZIRAN_WEB_AOT links the program into its own engine"
    : finishedEngine(root, output, natives, inputs);
  const mode = process.env.ZIRAN_WEB_PREVIEW;
  const preview = mode === "1" || mode === "prepare";
  const host = kept.folder && path.join(kept.folder, preview ? "preview-host" : "host");
  const engineFolder = kept.folder && path.join(kept.folder, "engine");
  if (!reason) {
    for (const folder of [host, engineFolder]) {
      if (folder) {
        fs.rmSync(folder, { recursive: true, force: true });
      }
    }
    return;
  }
  const scratch = fs.mkdtempSync(path.join(output, "native-build-"));
  try {
    const {
      command: compiler,
      version,
      identity: toolchain,
      files: toolFiles
    } = emscriptenCompiler(reason);
    if (inputs) {
      for (const file of toolFiles) {
        inputs.tools.add(file);
        inputs.add(file);
      }
    }
    const libraries = [...new Set(natives.ports)];
    const usesDeriveWorker = libraries.includes("crypto_worker");
    const hostSuspension = natives.features?.includes("host-suspension");
    const asyncTasks = natives.features?.includes("async");
    const noWaits = natives.features?.includes("no-waits");
    // Resumable bytecode can leave the stack. Linked LLVM bodies, like a host
    // service that waits, must preserve their stack across coroutine yields.
    const asyncify = hostSuspension || (compiled.length > 0 && asyncTasks && !noWaits);
    const usesCairo = libraries.includes("cairo");
    const emscriptenPorts = new Set(libraries);
    emscriptenPorts.delete("openssl");
    emscriptenPorts.delete("crypto_worker");
    emscriptenPorts.delete("cairo");
    emscriptenPorts.delete("libavif");
    emscriptenPorts.delete("theoradec");
    if (usesCairo) {
      emscriptenPorts.add("libpng");
      emscriptenPorts.add("freetype");
    }
    const ports = [...emscriptenPorts].map((name) => {
      if (!/^[a-z0-9_]+$/.test(name)) {
        throw Error(`invalid Emscripten port: ${name}`);
      }
      return `--use-port=${name}`;
    });
    const helper = fileURLToPath(new URL("../kept.sh", import.meta.url));
    function buildLibrary(name: string) {
      inputs?.add(fileURLToPath(new URL(`./${name}.sh`, import.meta.url)));
      inputs?.add(helper);
      return execFileSync(
        "sh",
        [
          fileURLToPath(new URL(`./${name}.sh`, import.meta.url)),
          compiler,
          asyncify ? "emscripten" : "wasm"
        ],
        { encoding: "utf8", stdio: ["ignore", "pipe", "inherit"] }
      ).trim();
    }
    const cairo = usesCairo ? buildLibrary("cairo") : undefined;
    const theora = libraries.includes("theoradec") ? buildLibrary("theora") : undefined;
    const avif = libraries.includes("libavif") ? buildLibrary("avif") : undefined;
    if (libraries.includes("openssl")) {
      inputs?.add(fileURLToPath(new URL("./openssl.sh", import.meta.url)));
      inputs?.add(helper);
    }
    const openssl = libraries.includes("openssl")
      ? execFileSync(
          "sh",
          [fileURLToPath(new URL("./openssl.sh", import.meta.url)), root, compiler],
          {
            encoding: "utf8",
            stdio: ["ignore", "pipe", "inherit"]
          }
        ).trim()
      : undefined;
    // An explicit staging directory supplies application files at /app.
    // Emscripten hydrates this package before createModule resolves and before
    // any app code starts. Provider files keep their separate /ziran namespace.
    const assetSetting = process.env.ZIRAN_WEB_ASSETS;
    if (assetSetting !== undefined && assetSetting.trim() === "") {
      throw Error("ZIRAN_WEB_ASSETS must name an application asset directory");
    }
    const assets = assetSetting === undefined ? undefined : path.resolve(assetSetting);
    if (assets !== undefined && !fs.statSync(assets).isDirectory()) {
      throw Error("ZIRAN_WEB_ASSETS must name an application asset directory");
    }
    fs.rmSync(path.join(output, "native-module.data"), { force: true });
    const files = new Map<string, string>();
    const zones = natives.features?.includes("zoneinfo") ? zoneFiles() : [];
    for (const file of [...(natives.files ?? []), ...zones]) {
      if (
        !file.path.startsWith("/ziran/") ||
        file.path.includes("\\") ||
        path.posix.normalize(file.path) !== file.path ||
        file.path.endsWith("/") ||
        !fs.statSync(file.source).isFile()
      ) {
        throw Error("invalid native provider file");
      }
      const previous = files.get(file.path);
      if (previous && previous !== file.source) {
        throw Error(`native provider file collision: ${file.path}`);
      }
      files.set(file.path, file.source);
    }
    const compiledObject = path.join(scratch, "compiled.o");
    const inputLibrary = path.join(root, "src/platform/web/input-library.js");
    // An engine that runs the program translates its busy functions to Wasm.
    const live = !ahead && natives.features?.includes("c-executor");
    const register = path.resolve(scratch, "register.c");
    const declare = natives.initializers.map((name) => {
      if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(name)) {
        throw Error(`invalid native registration function: ${name}`);
      }
      return `void ${name}(ZxRuntime *, void *);\n`;
    });
    // Such an engine is cut to what its program needs. A preview's engine has to run
    // every version of the program.
    const parts = live && !preview && !asyncify;
    fs.writeFileSync(
      register,
      '#include "zx/runtime.h"\n' +
        'const char zx_app_root[] = "/app";\n' +
        declare.join("") +
        (compiled.length ? "void zx_native_bind(ZxRuntime *);\n" : "") +
        (live ? "void zx_live_bind(ZxRuntime *);\n" : "") +
        "void zx_web_register(ZxRuntime *r) {\n" +
        (compiled.length ? "  zx_native_bind(r);\n" : "") +
        natives.initializers.map((name) => `  ${name}(r, NULL);\n`).join("") +
        (live ? "  if (ZX_EXISTS(ZX_PART_LIVE)) {\n    zx_live_bind(r);\n  }\n" : "") +
        "}\n"
    );
    const core = [
      ...(parts ? ["wasm/table"] : []),
      "value",
      "native",
      "protect",
      "frontend",
      "number",
      "load",
      "resources",
      "execute",
      path.join(root, "src/platform/web/apps.c"),
      ...(asyncTasks ? ["async", "fiber"] : []),
      ...(asyncTasks && (asyncify || noWaits) ? ["context"] : []),
      // The compiler has seen whether anything in the program uses patterns.
      ...(natives.features?.includes("no-patterns")
        ? ["pattern_missing"]
        : ["pattern", path.join(root, "src/pcre2.c")]),
      path.join(root, "modules/json/host.c"),
      ...(compiled.length || live ? ["compiled"] : []),
      ...(live ? ["wasm/translate"] : []),
      ...(live && !compiled.length ? ["wasm/no_bodies"] : [])
    ]
      .map((name) => (name.endsWith(".c") ? name : path.join(root, `src/zx/${name}.c`)))
      .filter(
        (file) =>
          !natives.sources.some(
            (source) =>
              path.resolve(source) === file ||
              (file === path.join(root, "modules/json/host.c") &&
                path.resolve(source).endsWith("/json/host.c"))
          )
      );
    // Only C code of the program itself and files that travel with it need Emscripten's
    // file system, which is most of the engine's script.
    const fileSystem =
      assets !== undefined ||
      files.size > 0 ||
      natives.initializers.length > 0 ||
      natives.features?.includes("command-files");
    // Keep on-demand Play builds fast. SDK preparation can spend more time
    // optimizing the host because every matching project shares the result.
    const includes = [
      "-I",
      path.resolve(root, "src"),
      ...natives.includes.flatMap((directory) => ["-iquote", path.resolve(directory)]),
      ...(theora ? ["-I", path.join(theora, "include")] : []),
      ...(avif ? ["-isystem", path.join(avif, "include")] : []),
      ...(cairo ? ["-isystem", path.join(cairo, "include", "cairo")] : []),
      ...(openssl ? ["-isystem", path.join(openssl, "include")] : [])
    ];
    const optimization = ahead ? "-Oz" : "-O2";
    const compiling = [
      "-std=gnu11",
      // Asyncify can expand unoptimized functions past WebKit’s 50,000-local limit.
      mode === "1" ? (asyncify ? "-O1" : "-O0") : optimization,
      ...(preview ? ["-DZIRAN_WEB_PREVIEW"] : []),
      "-Wall",
      "-Wextra",
      ...(asyncify
        ? ["-sSUPPORT_LONGJMP=emscripten", ...(live ? ["-DZX_WASM_ASYNCIFY"] : [])]
        : ["-fwasm-exceptions", "-sSUPPORT_LONGJMP=wasm"]),
      ...(asyncTasks && !asyncify && !noWaits ? ["-DZX_RESUMABLE"] : []),
      ...(noWaits ? ["-DZX_NO_WAITS"] : []),
      ...(hostSuspension ? ["-DZIRAN_WEB_HOST_SUSPENSION"] : []),
      ...(live ? ["-DZX_LIVE_CODE=512"] : []),
      ...(parts ? ["-DZX_PARTS"] : []),
      ...(asyncTasks ? [] : ["-DZX_NO_ASYNC"]),
      ...includes,
      ...ports
    ];
    const sources = [
      ...core,
      path.join(root, "src/platform/web/native.c"),
      register,
      ...new Set(natives.sources)
    ];
    const linking = [
      ...(preview ? ["-sASSERTIONS=0"] : []),
      "--no-entry",
      // 512 calls of a program fit, also those that take a few KB each. The engine
      // checks it, so a call that takes more ends in an error.
      "-sSTACK_SIZE=4194304",
      ...(asyncify
        ? [
            "-sASYNCIFY=1",
            // Browser image decoding can suspend inside a guest call.
            "-sASYNCIFY_STACK_SIZE=65536",
            // Translated functions suspend with the engine.
            ...(live
              ? ["-sBINARYEN_EXTRA_PASSES=--pass-arg=asyncify-export-globals"]
              : [])
          ]
        : []),
      ...(live ? ["-sALLOW_TABLE_GROWTH=1"] : []),
      ...(natives.features?.includes("view") ? ["-sSTACK_SIZE=8388608"] : []),
      "-sMODULARIZE=1",
      "-sEXPORT_ES6=1",
      usesDeriveWorker ? "-sENVIRONMENT=web,node,worker" : "-sENVIRONMENT=web,node",
      "-sALLOW_MEMORY_GROWTH=1",
      ...(fileSystem
        ? ["-lidbfs.js"]
        : ["-sFILESYSTEM=0", "--js-library", inputLibrary]),
      ...(natives.features?.includes("webgl2")
        ? ["-sMIN_WEBGL_VERSION=2", "-sMAX_WEBGL_VERSION=2"]
        : []),
      "-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU16,HEAPU32" +
        (natives.features?.includes("command-files") ? ",FS,IDBFS" : ""),
      "-sINCOMING_MODULE_JS_API=wasmBinary,stdin,printErr",
      ...(compiled.length ? [compiledObject] : []),
      ...[...new Set(natives.libraries ?? [])].flatMap((file) => [
        "--js-library",
        file
      ]),
      ...(theora ? [path.join(theora, "lib/libtheoradec.a")] : []),
      ...(avif
        ? [path.join(avif, "lib/libavif.a"), path.join(avif, "lib/libdav1d.a")]
        : []),
      ...(cairo
        ? [path.join(cairo, "lib/libcairo.a"), path.join(cairo, "lib/libpixman-1.a")]
        : []),
      ...(assets === undefined
        ? []
        : ["--preload-file", `${assets.replaceAll("@", "@@")}@/app`]),
      ...[...files].flatMap(([target, source]) => [
        assets === undefined ? "--embed-file" : "--preload-file",
        `${source.replaceAll("@", "@@")}@${target.replaceAll("@", "@@")}`
      ]),
      ...(openssl ? [path.join(openssl, "libcrypto.a")] : [])
    ];
    // Ask the actual SDK compile which headers it used. Keep depfiles out
    // of the checkout and collect each translation unit on stdout.
    const noting = ["-MMD", "-MF", "-", "-MT", "zx"];
    const arguments_ = [...noting, ...compiling, ...sources, ...linking];
    // A first SDK build may have just produced these files. Snapshot them
    // before hashing and linking, so a later edit still prevents reuse.
    const libraryFiles = [
      ...(theora
        ? [
            path.join(theora, "include/theora/theoradec.h"),
            path.join(theora, "lib/libtheoradec.a"),
            path.join(theora, "licenses.txt")
          ]
        : []),
      ...(avif
        ? [
            path.join(avif, "include/avif/avif.h"),
            path.join(avif, "lib/libavif.a"),
            path.join(avif, "lib/libdav1d.a"),
            path.join(avif, "licenses.txt")
          ]
        : []),
      ...(cairo
        ? [
            path.join(cairo, "lib/libcairo.a"),
            path.join(cairo, "lib/libpixman-1.a"),
            path.join(cairo, "licenses.txt")
          ]
        : []),
      ...(openssl ? [path.join(openssl, "libcrypto.a")] : [])
    ];
    if (inputs) {
      for (const file of libraryFiles) {
        inputs.generated.set(file, fs.statSync(file, { bigint: true }).ctimeNs);
      }
    }
    const tool = {
      compiler,
      version,
      toolchain,
      flags: process.env.EMCC_CFLAGS,
      config: process.env.EM_CONFIG,
      cpath: process.env.CPATH,
      includes: process.env.C_INCLUDE_PATH
    };
    const identity = {
      tool,
      arguments: arguments_.map((arg) =>
        arg.replaceAll(scratch, "<scratch>").replaceAll(output, "<output>")
      ),
      registration: fs.readFileSync(register, "utf8"),
      natives
    };
    const hostSources = [
      ...core,
      path.join(root, "src/platform/web/native.c"),
      ...(fileSystem ? [] : [inputLibrary]),
      fileURLToPath(import.meta.url),
      ...["host-cache.ts", "parts.ts", "zoneinfo.ts"].map((name) =>
        fileURLToPath(new URL(`./${name}`, import.meta.url))
      ),
      ...natives.sources,
      ...(natives.libraries ?? []),
      ...(usesDeriveWorker
        ? [fileURLToPath(new URL(`./${deriveWorker}`, import.meta.url))]
        : []),
      ...[...files.values()],
      ...libraryFiles
    ];
    const cache = hostCache(
      host,
      root,
      output,
      identity,
      hostSources,
      natives.includes,
      assets,
      inputs,
      compiled
    );
    if (cache.restore()) {
      return;
    }
    if (compiled.length) {
      execFileSync(
        compiler,
        ["-r", optimization, "-Wno-override-module", ...compiled, "-o", compiledObject],
        { stdio: "inherit" }
      );
    }
    const script = path.join(output, "native-module.mjs");
    const run = (...list: string[]) =>
      execFileSync(compiler, list, {
        stdio: ["ignore", "pipe", "inherit"],
        encoding: "utf8",
        maxBuffer: 16 * 1024 * 1024
      });
    // Keep the short-lived registration source in the link invocation. Its
    // path changes every build and must appear in this build's dependencies.
    function buildObjects(ordered: string[], ...link: string[]) {
      // Each way to compile the engine has its own objects, so that builds of
      // different apps can use them in turn.
      const target = [
        "web",
        ...(preview ? ["preview"] : []),
        ...(asyncify ? ["waits"] : [])
      ];
      const { objects, dependencies } = compileObjects(
        scratch,
        compiler,
        tool,
        compiling,
        ordered.filter((file) => file !== register),
        target.join("-"),
        // Published engine manifests contain SDK sources, never system headers.
        "-MMD",
        kept.project
      );
      objects.splice(ordered.indexOf(register), 0, register);
      const registration = run(...noting, ...compiling, ...objects, ...link);
      return dependencies.concat(dependencyRules(registration, process.cwd()));
    }
    let dependencies: string[][];
    if (parts || (compiled.length && !ahead)) {
      const objects = path.join(scratch, "engine.o");
      // Selective LLVM units include the image digest. Keep them out of the
      // reusable C object, then link and optimize each page with its own units.
      const engine = compiled.length
        ? hostCache(
            engineFolder,
            root,
            scratch,
            { ...identity, stage: "engine" },
            hostSources,
            natives.includes,
            assets,
            inputs
          )
        : undefined;
      const rules = path.join(scratch, "engine.d.json");
      if (engine?.restore()) {
        // Only the generated registration unit moves with the scratch directory.
        const saved: string[][] = JSON.parse(fs.readFileSync(rules, "utf8"));
        dependencies = saved.map((rule) =>
          rule.map((file) => (file === "<register.c>" ? register : file))
        );
      } else {
        // With -r, wasm-ld keeps an EM_JS function as an import only if the file that
        // defines it comes before the files that call it. The first file begins the
        // function table: see src/zx/wasm/table.c.
        const scripted = (file: string) =>
          /\bEM_(ASYNC_)?JS\s*\(/.test(fs.readFileSync(file, "utf8"));
        const [first, ...rest] = sources;
        const ordered = [
          first,
          ...rest.filter(scripted),
          ...rest.filter((file) => !scripted(file))
        ];
        dependencies = buildObjects(ordered, "-r", "-o", objects);
        if (engine) {
          const saved = dependencies.map((rule) =>
            rule.map((file) => (file === register ? "<register.c>" : file))
          );
          fs.writeFileSync(rules, JSON.stringify(saved));
          engine.save(["engine.o", "engine.d.json"], dependencies, sources);
        }
      }
      const link = [...compiling, objects, ...linking];
      if (parts) {
        linkParts(run, link, script, scratch);
      } else {
        run(...link, "-o", script);
      }
    } else {
      dependencies = buildObjects(sources, ...linking, "-o", script);
    }
    const { code } = transformSync(fs.readFileSync(script, "utf8"), {
      format: "esm",
      minify: true
    });
    fs.writeFileSync(script, code);
    for (const [name, library] of Object.entries({ cairo, avif, theora })) {
      const licenses = path.join(output, `native-${name}-licenses.txt`);
      if (library) {
        fs.copyFileSync(path.join(library, "licenses.txt"), licenses);
      } else {
        fs.rmSync(licenses, { force: true });
      }
    }
    const workerOutput = path.join(output, deriveWorker);
    if (usesDeriveWorker) {
      fs.copyFileSync(
        fileURLToPath(new URL(`./${deriveWorker}`, import.meta.url)),
        workerOutput
      );
    } else {
      fs.rmSync(workerOutput, { force: true });
    }
    cache.save(
      nativeArtifacts.filter((name) => name !== "native.js"),
      dependencies,
      sources
    );
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}
