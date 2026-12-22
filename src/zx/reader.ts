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
  const { status, error } = getBuiltinModule("node:child_process").spawnSync(
    "make",
    ["-s", "BUILD_DIR=" + path.dirname(file), file],
    { cwd: root, stdio: ["ignore", "ignore", "inherit"] }
  );
  if (error || status !== 0) {
    const reason = error?.message ?? `make exited with status ${status}`;
    throw Error(
      `Cannot build the ZX image reader ${file}: ${reason}. It needs make and ` +
        "Emscripten. Set EMCC to the emcc executable if it is not on PATH."
    );
  }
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
  read_graph(bytes: number, size: number): number;
  zx_numeric_shape(id: number): number;
  zx_numeric_start(id: number): number;
  zx_numeric_apply(id: number, x: number, y: number): number;
}

// Typed numeric builtins through the engine's own dispatch and C99 math core.
export interface NumericCore {
  shape(id: number): number;
  start(id: number): number;
  apply(id: number, x: number, y: number): number;
}

export function readGraph(bytes: Uint8Array) {
  if (!reader) {
    if (typeof process === "undefined" || !process.getBuiltinModule) {
      throw Error("Missing ZX01 reader");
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
      fd_close: noFiles,
      /* Standalone wasm routes clock_gettime here; profiling and future core
       * clock use must not make the reader uninstantiable. */
      clock_time_get(id: number, precision: number, out: number): number {
        new DataView(wasm.memory.buffer).setBigUint64(
          out,
          BigInt(Math.round(performance.now() * 1e6)),
          true
        );
        return 0;
      },
      /* getenv reads through these; the reader sees an empty environment. */
      environ_sizes_get(count_ptr: number, buf_size_ptr: number): number {
        const view = new DataView(wasm.memory.buffer);
        view.setUint32(count_ptr, 0, true);
        view.setUint32(buf_size_ptr, 0, true);
        return 0;
      },
      environ_get(environ_ptr: number, buf_ptr: number): number {
        return 0;
      }
    }
  }).exports as unknown as GraphReader;
  wasm._initialize();
  const at = wasm.malloc(bytes.length);
  if (!at) {
    throw Error("Cannot allocate ZX image");
  }
  new Uint8Array(wasm.memory.buffer, at, bytes.length).set(bytes);
  const start = wasm.read_graph(at, bytes.length);
  const numeric: NumericCore = {
    shape: wasm.zx_numeric_shape,
    start: wasm.zx_numeric_start,
    apply: wasm.zx_numeric_apply
  };
  return { memory: wasm.memory.buffer, start, numeric };
}
