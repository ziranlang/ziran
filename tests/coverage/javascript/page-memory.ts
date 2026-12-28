import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Use the page realm's memory and test observable buffer semantics without
// compiling a Wasm module or relying on cross-origin isolation.
export function pageMemory(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const wasm=window.WebAssembly;const memory=new wasm.Memory({initial:1,maximum:2});`;
  run(
    "WebAssembly",
    setup + `print(wasm===globalThis.WebAssembly,memory.buffer.byteLength);`
  );
  run(
    "WebAssembly.Memory",
    setup +
      `const second=new wasm.Memory({initial:1});new Uint8Array(memory.buffer)[2]=37;print(memory.buffer!==second.buffer,new Uint8Array(second.buffer)[2]);`
  );
  run(
    "WebAssembly.Memory.buffer",
    setup +
      `const old=memory.buffer;print(old===memory.buffer,old.byteLength);memory.grow(0);print(old===memory.buffer,old.byteLength,memory.buffer.byteLength);`
  );
  run(
    "WebAssembly.Memory.grow",
    setup +
      `const before=new Uint8Array(memory.buffer);before[65535]=29;print(memory.grow(1),before.byteLength);const after=new Uint8Array(memory.buffer);print(after.byteLength,after[65535],after[65536]);`
  );
  run(
    "WebAssembly.MemoryDescriptor.initial",
    `const options:WebAssembly.MemoryDescriptor={initial:0};const a=new window.WebAssembly.Memory(options);options.initial=2;const b=new window.WebAssembly.Memory(options);print(a.buffer.byteLength,b.buffer.byteLength,a.grow(1),a.buffer.byteLength);`
  );
  run(
    "WebAssembly.MemoryDescriptor.maximum",
    setup +
      `const old=memory.buffer;try{memory.grow(2);}catch(e){print((e as Error).name);}print(memory.buffer===old,memory.grow(1),memory.buffer.byteLength);`
  );
  run(
    "WebAssembly.MemoryDescriptor.shared",
    `const a=new window.WebAssembly.Memory({initial:1,maximum:2,shared:true});const old=a.buffer;new Uint8Array(old)[3]=18;print(a.grow(1),old.byteLength,a.buffer.byteLength);const fresh=new Uint8Array(a.buffer);print(fresh[3]);fresh[3]=42;print(new Uint8Array(old)[3]);`
  );
}
