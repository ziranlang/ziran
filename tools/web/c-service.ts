import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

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

export function buildCService(service: CService, output: string) {
  const exports = ["zx_c_capacity", "zx_c_request", "zx_c_reply", "zx_c_call"];
  execFileSync(
    process.env.ZIRAN_WASM_CC || "clang",
    [
      "--target=wasm32-unknown-unknown",
      "-fuse-ld=lld",
      "-std=c11",
      "-O2",
      "-ffreestanding",
      "-nostdlib",
      "-Wall",
      "-Wextra",
      `-DZX_C_ENTRY=${service.entry}`,
      "-I",
      host,
      ...service.sources,
      path.join(host, "c_service_wasm.c"),
      "-Wl,--no-entry,--export-memory",
      ...exports.map((symbol) => `-Wl,--export=${symbol}`),
      "-o",
      output
    ],
    { stdio: "inherit" }
  );
}
