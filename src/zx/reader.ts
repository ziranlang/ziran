// Use the production C verifier for every graph, including browser previews.
// Reuse compiled code, but never share mutable memory between images.
let reader: WebAssembly.Module | undefined;

export function installReader(bytes: Uint8Array<ArrayBuffer>) {
  reader = new WebAssembly.Module(bytes);
}

function readerPath() {
  const { getBuiltinModule, env } = process;
  const path = getBuiltinModule("node:path");
  const root =
    env.ZIRAN_ROOT ||
    getBuiltinModule("node:url").fileURLToPath(new URL("../../", import.meta.url));
  const file = path.resolve(root, env.BUILD_DIR || "build", "zx-reader.wasm");
  getBuiltinModule("node:child_process").execFileSync(
    "make",
    ["-s", "BUILD_DIR=" + path.dirname(file), file],
    { cwd: root, stdio: ["ignore", "ignore", "inherit"] }
  );
  return file;
}

// Shared by browser hosts, benchmark pages and frozen Node workers. The
// caller bundles from the project root with esbuild's binary Wasm loader.
export function readerSetup() {
  return `import {installReader} from './src/zx/reader.ts';
    import reader from ${JSON.stringify(readerPath())}; installReader(reader);\n`;
}

interface GraphReader {
  memory: WebAssembly.Memory;
  _initialize(): void;
  malloc(size: number): number;
  read_graph(bytes: number, size: number, length: number): number;
}

export function readGraph(bytes: Uint8Array) {
  if (!reader) {
    if (typeof process === "undefined" || !process.getBuiltinModule) {
      throw Error("Missing ZX03 reader");
    }
    installReader(process.getBuiltinModule("node:fs").readFileSync(readerPath()));
  }
  function error(address: number): never {
    const text = new Uint8Array(wasm.memory.buffer, address);
    throw Error(new TextDecoder().decode(text.subarray(0, text.indexOf(0))));
  }
  function noFiles(): never {
    throw Error("Unexpected filesystem access in ZX reader");
  }
  const wasm = new WebAssembly.Instance(reader!, {
    zx: { error },
    env: { emscripten_notify_memory_growth() {} },
    wasi_snapshot_preview1: {
      fd_read: noFiles,
      fd_write: noFiles,
      fd_seek: noFiles,
      fd_close: noFiles
    }
  }).exports as unknown as GraphReader;
  wasm._initialize();
  const at = wasm.malloc(bytes.length + 4);
  if (!at) {
    throw Error("Cannot allocate ZX image");
  }
  new Uint8Array(wasm.memory.buffer, at + 4, bytes.length).set(bytes);
  const start = wasm.read_graph(at + 4, bytes.length, at);
  const length = new DataView(wasm.memory.buffer).getUint32(at, true);
  return new Uint8Array(wasm.memory.buffer, start, length);
}
