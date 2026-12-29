import type { browserProbes } from "./browser.ts";

// (module (import "env" "inc" (func (param i32) (result i32))) (export "step" (func 0)))
// The custom section "tag" has two payload bytes, 7 and 42.
const setup = `const w=window.WebAssembly;const bytes=new Uint8Array([
0,97,115,109,1,0,0,0,
0,6,3,116,97,103,7,42,
1,6,1,96,1,127,1,127,
2,11,1,3,101,110,118,3,105,110,99,0,0,
7,8,1,4,115,116,101,112,0,0]);
const imports={env:{inc:(n:number)=>n+1}};`;
const moduleSetup = setup + `const m=new w.Module(bytes);`;
const instanceSetup = moduleSetup + `const i=new w.Instance(m,imports);`;
const invoke = `const step=i.exports.step as (n:number)=>number;print(step(41),step(-3));`;
const response = `const response=new window.Response(bytes,{headers:{'Content-Type':'application/wasm'}});`;

export function wasmModules({ run, group }: ReturnType<typeof browserProbes>) {
  group("WebAssembly", setup, {
    validate: `print(w.validate(bytes),w.validate(bytes.subarray(0,-1)));bytes[0]=1;print(w.validate(bytes));`,
    Module: `const m=new w.Module(bytes);print(m instanceof w.Module,Object.prototype.toString.call(m));try{new w.Module(bytes.subarray(0,-1));}catch(e){print(e instanceof w.CompileError);}`
  });
  group("WebAssembly.Module", moduleSetup, {
    prototype: `print(Object.getPrototypeOf(m)===w.Module.prototype,w.Module.prototype.constructor===w.Module);`,
    exports: `const a=w.Module.exports(m);print(a.length,a[0].name,a[0].kind,a!==w.Module.exports(m));`,
    imports: `const a=w.Module.imports(m);print(a.length,a[0].module,a[0].name,a[0].kind,a!==w.Module.imports(m));`,
    customSections: `const a=w.Module.customSections(m,'tag');print(a.length,new Uint8Array(a[0]).join(),w.Module.customSections(m,'absent').length);`
  });
  for (const kind of ["Import", "Export"]) {
    const fields = kind === "Import" ? ["module", "name", "kind"] : ["name", "kind"];
    for (const key of fields) {
      run(
        `WebAssembly.Module${kind}Descriptor.${key}`,
        moduleSetup +
          `const descriptors:WebAssembly.Module${kind}Descriptor[]=w.Module.${kind.toLowerCase()}s(m);const d=descriptors[0];print(d.${key},Object.hasOwn(d,'${key}'),Object.getOwnPropertyDescriptor(d,'${key}')?.enumerable);`
      );
    }
  }
  run(
    "WebAssembly.Instance",
    instanceSetup +
      invoke +
      `try{new w.Instance(m,{env:{}});}catch(e){print(e instanceof w.LinkError);}`
  );
  group("WebAssembly.Instance", instanceSetup, {
    prototype: `print(Object.getPrototypeOf(i)===w.Instance.prototype,w.Instance.prototype.constructor===w.Instance);`,
    exports:
      `print(i.exports===i.exports,Object.getPrototypeOf(i.exports)===null,Object.isFrozen(i.exports),Object.keys(i.exports).join());` +
      invoke
  });
  for (const streaming of [false, true]) {
    const suffix = streaming ? "Streaming" : "";
    const prefix = setup + (streaming ? response : "");
    const arg = streaming ? "response" : "bytes";
    run(
      "WebAssembly.compile" + suffix,
      prefix +
        `const m=await w.compile${suffix}(${arg});print(m instanceof w.Module,w.Module.exports(m)[0].name);const i=new w.Instance(m,imports);` +
        invoke,
      true
    );
    run(
      "WebAssembly.instantiate" + suffix,
      prefix +
        `const result=await w.instantiate${suffix}(${arg},imports);const i=result.instance;print(result.module instanceof w.Module,i instanceof w.Instance);` +
        invoke,
      true
    );
  }
  const result =
    setup +
    `const r:WebAssembly.WebAssemblyInstantiatedSource=await w.instantiate(bytes,imports);`;
  run(
    "WebAssembly.WebAssemblyInstantiatedSource.instance",
    result + `const i=r.instance;print(i instanceof w.Instance);` + invoke,
    true
  );
  run(
    "WebAssembly.WebAssemblyInstantiatedSource.module",
    result +
      `const i=await w.instantiate(r.module,imports);print(i!==r.instance,w.Module.imports(r.module)[0].name);` +
      invoke,
    true
  );
  const memory = `const m=new window.WebAssembly.Memory({initial:1,maximum:3});new Uint8Array(m.buffer)[2]=42;`;
  group("WebAssembly.Memory", memory, {
    toResizableBuffer: `const b=m.toResizableBuffer();print(b.resizable,b.byteLength,b.maxByteLength);m.grow(1);print(b.byteLength,new Uint8Array(b)[2],m.buffer===b);`,
    toFixedLengthBuffer: `const previous=m.toResizableBuffer();const b=m.toFixedLengthBuffer();print(previous.byteLength,b.resizable,b.byteLength,new Uint8Array(b)[2]);m.grow(1);print(b.byteLength,m.buffer.byteLength);`
  });
  // Importing a function from a string-constant namespace is invalid.
  run(
    "WebAssembly.WebAssemblyCompileOptions.importedStringConstants",
    setup +
      `const options:WebAssembly.WebAssemblyCompileOptions={importedStringConstants:'env'};print(w.validate(bytes),w.validate(bytes,options));`
  );
  // A JS string builtin must match the signature specified for it. This module
  // imports wasm:js-string.length with an i32 parameter instead of externref.
  run(
    "WebAssembly.WebAssemblyCompileOptions.builtins",
    `const w=window.WebAssembly;const bytes=new Uint8Array([0,97,115,109,1,0,0,0,1,6,1,96,1,127,1,127,2,25,1,14,119,97,115,109,58,106,115,45,115,116,114,105,110,103,6,108,101,110,103,116,104,0,0]);const options:WebAssembly.WebAssemblyCompileOptions={builtins:['js-string']};print(w.validate(bytes),w.validate(bytes,options));`
  );
  run(
    "WebAssembly.ValueTypeMap.v128",
    `const w=window.WebAssembly;const value:keyof WebAssembly.ValueTypeMap='v128';const bytes=new Uint8Array([0,97,115,109,1,0,0,0,6,22,1,123,0,253,12,...new Array(16).fill(0),11,7,5,1,1,103,3,0]);const g=new w.Instance(new w.Module(bytes)).exports.g as WebAssembly.Global;print(g instanceof w.Global);try{print(g.value);}catch(e){print((e as Error).name);}try{new w.Global({value});}catch(e){print((e as Error).name);}`
  );
}
