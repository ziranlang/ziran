// Use the production C verifier for every graph, including browser previews.
// Reuse compiled code, but never share mutable memory between images.
let reader: WebAssembly.Module | undefined;

// Compiles the SDK's own bytes, by default an empty module.
export function compileModule(bytes = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0])) {
  try {
    return new WebAssembly.Module(bytes);
  } catch (error) {
    // The bytes are right, so it is the page that refuses to compile them.
    if (error instanceof WebAssembly.CompileError || error instanceof EvalError) {
      throw Error(
        "This page's security rules (Content-Security-Policy) do not allow WebAssembly. " +
          "Add 'wasm-unsafe-eval' to script-src.",
        { cause: error }
      );
    }
    throw error;
  }
}

export function installReader(bytes: Uint8Array<ArrayBuffer>) {
  reader = compileModule(bytes);
}

function readerPath() {
  const { getBuiltinModule, env } = process;
  const path = getBuiltinModule("node:path");
  const root =
    env.ZIRAN_ROOT ||
    getBuiltinModule("node:url").fileURLToPath(new URL("../../", import.meta.url));
  // The tool uses the finished reader, or says why it cannot and builds one.
  const { status, stdout, stderr } = getBuiltinModule("node:child_process").spawnSync(
    process.execPath,
    [path.join(root, "tools/web/reader.mjs")],
    { encoding: "utf8", env: { ...env, ZIRAN_ROOT: root } }
  );
  if (status !== 0) {
    throw Error(stderr?.trim() || "Cannot find a ZX image reader");
  }
  return stdout.trim();
}

// Shared by browser hosts, benchmark pages and frozen Node workers. The
// caller bundles from the project root with esbuild's binary Wasm loader. FAILED
// is code that shows the error, for a page that has nothing else to show it.
export function readerSetup(failed = "") {
  return `import {installReader} from './src/zx/reader.ts';
    import reader from ${JSON.stringify(readerPath())};
    try{installReader(reader);}catch(error){${failed}throw error;}\n`;
}

// The same for a page whose engine reads the image: only the check whether the page
// may compile WebAssembly.
export function engineSetup(failed = "") {
  return `import {compileModule} from './src/zx/reader.ts';
    try{compileModule();}catch(error){${failed}throw error;}\n`;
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
