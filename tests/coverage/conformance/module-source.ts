import vm from "node:vm";
import { wasmSource, type Dependencies } from "./resource-files.ts";

// Only Node's native ESM loader accepts a Wasm source-phase dependency.
// Run this graph in a fresh permission-restricted process. The hooks own
// the entire graph and never delegate to the filesystem or package resolver.
export async function runModuleSource(input: {
  id: string;
  source: string;
  helpers: string;
  dependencies: Dependencies;
  module: boolean;
  async: boolean;
}) {
  if (
    !process.permission ||
    process.permission.has("child") ||
    process.permission.has("fs.write")
  ) {
    throw Error("Module source reference requires a restricted process");
  }
  const entry = new URL(input.id, "test262://suite/").href;
  const graph = new Map<string, string>();
  for (const [id, source] of Object.entries(input.dependencies)) {
    if (typeof source !== "string") {
      throw Error("Expected a JavaScript dependency");
    }
    graph.set(new URL(id, "test262://suite/").href, source);
  }
  graph.set(entry, input.source);
  const wasm = "test262://suite/module.wasm";
  let loaded = false;
  const { registerHooks } = await import("node:module");
  const hooks = registerHooks({
    resolve(specifier, context) {
      if (specifier === "<module source>") {
        return { url: wasm, shortCircuit: true };
      }
      const url =
        specifier === entry ? entry : new URL(specifier, context.parentURL).href;
      if (!graph.has(url)) {
        throw Error(`Unknown Test262 import ${specifier}`);
      }
      return { url, shortCircuit: true };
    },
    load(url) {
      if (url === wasm) {
        loaded = true;
        return { format: "wasm", source: Buffer.from(wasmSource), shortCircuit: true };
      }
      const source = graph.get(url);
      if (source === undefined) {
        throw Error(`Unknown Test262 module ${url}`);
      }
      return { format: "module", source, shortCircuit: true };
    }
  });
  try {
    vm.runInThisContext(
      `const $262 = {AbstractModuleSource: Object.getPrototypeOf(WebAssembly.Module)};
      if ($262.AbstractModuleSource === Function.prototype) throw Error("Missing AbstractModuleSource");
      let __completion;
      function $DONE(error) {
        if (__completion !== undefined || error) __completion = -1;
        else __completion = __checks;
      }
      ${input.helpers}`,
      { timeout: 1500 }
    );
    if (input.module) {
      await import(entry);
    } else {
      vm.runInThisContext(input.source, {
        timeout: 1500,
        importModuleDynamically: vm.constants.USE_MAIN_CONTEXT_DEFAULT_LOADER
      });
    }
    if (input.async) {
      await new Promise<void>((resolve) => process.once("beforeExit", () => resolve()));
    }
    const count = vm.runInThisContext(input.async ? "__completion" : "__checks");
    if (!loaded || !Number.isSafeInteger(count) || count < 0) {
      throw Error("Incomplete module source reference");
    }
    return count;
  } finally {
    hooks.deregister();
  }
}
