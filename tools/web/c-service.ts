import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { compileObjects, hostCache, type Kept } from "./host-cache.ts";

const host = fileURLToPath(new URL("../../modules/host/", import.meta.url));

interface CService {
  entry: string;
  sources: string[];
}

export function readCService(value: unknown, directory: string): CService {
  const spec = value as Partial<CService> & { abi?: number };
  if (
    typeof spec !== "object" ||
    spec === null ||
    spec.abi !== 1 ||
    typeof spec.entry !== "string" ||
    !/^[A-Za-z_][A-Za-z0-9_]*$/.test(spec.entry) ||
    !Array.isArray(spec.sources) ||
    spec.sources.length === 0 ||
    Object.keys(spec).length !== 3
  ) {
    throw Error(`invalid C service descriptor in ${directory}`);
  }
  const base = fs.realpathSync(directory);
  const sources = spec.sources.map((relative) => {
    if (typeof relative !== "string" || !relative.endsWith(".c")) {
      throw Error(`C service source must end in .c in ${directory}`);
    }
    const file = fs.realpathSync(path.resolve(base, relative));
    if (!file.startsWith(base + path.sep) || !fs.statSync(file).isFile()) {
      throw Error(`invalid C service source: ${relative}`);
    }
    return file;
  });
  return { entry: spec.entry, sources };
}

export function buildCService(
  service: CService,
  output: string,
  inputs?: Set<string>,
  kept: Kept = {}
) {
  const exports = ["zx_c_capacity", "zx_c_request", "zx_c_reply", "zx_c_call"];
  const compiler = process.env.ZIRAN_WASM_CC || "clang";
  const executable = compiler.includes("/")
    ? path.resolve(compiler)
    : (process.env.PATH ?? "")
        .split(path.delimiter)
        .map((dir) => path.resolve(dir, compiler))
        .find((file) => fs.existsSync(file));
  if (!executable) {
    throw Error(`Cannot locate compiler: ${compiler}`);
  }
  const tool = {
    executable,
    modified: fs.statSync(executable, { bigint: true }).ctimeNs.toString(),
    cpath: process.env.CPATH,
    includes: process.env.C_INCLUDE_PATH
  };
  const flags = [
    "--target=wasm32-unknown-unknown",
    "-std=c11",
    "-O2",
    "-ffreestanding",
    "-nostdlib",
    "-Wall",
    "-Wextra",
    `-DZX_C_ENTRY=${service.entry}`,
    "-I",
    host
  ];
  const sources = [...service.sources, path.join(host, "c_service_wasm.c")];
  const link = [
    "--target=wasm32-unknown-unknown",
    "-fuse-ld=lld",
    "-nostdlib",
    // wasm-ld otherwise replaces a mismatched service entry with a trap stub.
    "-Wl,--no-entry,--export-memory,--fatal-warnings",
    ...exports.map((symbol) => `-Wl,--export=${symbol}`)
  ];
  const scratch = fs.mkdtempSync(path.join(path.dirname(output), "service-build-"));
  try {
    // SDK packs carry the compiled module. Consumers need the provider and
    // host headers, but do not need Clang's builtin include directory.
    const mode = inputs ? "-MMD" : "-MD";
    const cache = hostCache(
      kept.folder && path.join(kept.folder, path.basename(output, ".wasm")),
      undefined,
      scratch,
      { tool, flags, link, sources, mode },
      sources,
      [host],
      undefined,
      inputs
    );
    const wasm = path.join(scratch, "service.wasm");
    if (!cache.restore()) {
      const { objects, dependencies } = compileObjects(
        scratch,
        executable,
        tool,
        flags,
        sources,
        "wasm",
        mode,
        kept.project
      );
      execFileSync(executable, [...link, ...objects, "-o", wasm], { stdio: "pipe" });
      cache.save(["service.wasm"], dependencies, sources);
    }
    fs.copyFileSync(wasm, output);
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}
