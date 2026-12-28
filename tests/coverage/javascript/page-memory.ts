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

export function wasmValues(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `
    const wasm=window.WebAssembly;
    const attempt=(fn:()=>unknown)=>{
      try{print(fn());}catch(e){print((e as Error).name);}
    };`;
  run(
    "WebAssembly.Global",
    setup +
      `
        const g=new wasm.Global({value:'i32'},12);
        print(g instanceof wasm.Global,g.value);
        attempt(()=>{g.value=3;});
        print(g.value);
        attempt(()=>Reflect.apply(wasm.Global,null,[{value:'i32'}]));`
  );
  group(
    "WebAssembly.Global",
    setup +
      `
        const g=new wasm.Global({value:'i32',mutable:true},42);`,
    {
      prototype: `
        print(Object.getPrototypeOf(g)===wasm.Global.prototype,
          wasm.Global.prototype.constructor===wasm.Global,Object.prototype.toString.call(g));
        attempt(()=>wasm.Global.prototype.valueOf.call({}));`,
      value: `
        print(g.value);
        g.value=-3.5;
        print(g.value);
        g.value=4294967297;
        print(g.value);
        attempt(()=>{g.value=3n as never;});
        print(g.value);`,
      valueOf: `
        print(g.valueOf(),wasm.Global.prototype.valueOf.call(g));
        g.value=79;
        print(g.valueOf(),Number(g));`
    }
  );
  group("WebAssembly.GlobalDescriptor", setup, {
    mutable: `
      const desc={value:'i32' as const,mutable:false};
      const a=new wasm.Global(desc,7);
      desc.mutable=true;
      const b=new wasm.Global(desc,9);
      attempt(()=>{a.value=11;});
      b.value=13;
      print(a.value,b.value);`,
    value: `
      attempt(()=>new wasm.Global({value:'invalid' as any}));
      for(const value of ['i32','f32','f64'] as const) print(value,new wasm.Global({value}).value);`
  });
  group("WebAssembly.ValueTypeMap", setup, {
    i32: `
      for(const x of [3.9,-3.9,2147483648,4294967296,NaN,Infinity])print(new wasm.Global({value:'i32'},x).value);`,
    f32: `
      const g=new wasm.Global({value:'f32',mutable:true},1/3);
      print(g.value===Math.fround(1/3));
      g.value=-0;
      print(Object.is(g.value,-0));
      g.value=16777217;
      print(g.value);`,
    f64: `
      const g=new wasm.Global({value:'f64',mutable:true},1/3);
      print(g.value===1/3);
      g.value=-0;
      print(Object.is(g.value,-0));
      g.value=NaN;
      print(Number.isNaN(g.value));`,
    i64: `
      const g=new wasm.Global({value:'i64',mutable:true},1n);
      print(String(g.value),typeof g.value);
      g.value=9223372036854775808n;
      print(String(g.value));
      attempt(()=>{g.value=1 as never;});
      print(String(g.value));`,
    externref: `
      const obj={x:1};
      const g=new wasm.Global({value:'externref',mutable:true},obj);
      print(g.value===obj);
      g.value=null;
      print(g.value);
      g.value=undefined;
      print(g.value);`,
    anyfunc: `
      const g=new wasm.Global({value:'anyfunc',mutable:true});
      print(g.value);
      attempt(()=>{g.value=()=>3;});
      print(g.value);
      g.value=null as unknown as Function;
      print(g.value);`
  });
  run(
    "WebAssembly.Table",
    setup +
      `
        const t=new wasm.Table({element:'externref',initial:2},'init');
        print(t instanceof wasm.Table,t.length,t.get(0),t.get(1));
        attempt(()=>Reflect.apply(wasm.Table,null,[{element:'anyfunc',initial:0}]));`
  );
  group(
    "WebAssembly.Table",
    setup +
      `
        const t=new wasm.Table({element:'externref',initial:2,maximum:4});`,
    {
      prototype: `
        print(Object.getPrototypeOf(t)===wasm.Table.prototype,
          wasm.Table.prototype.constructor===wasm.Table,Object.prototype.toString.call(t));
        attempt(()=>wasm.Table.prototype.get.call({},0));`,
      length: `
        print(t.length);
        t.grow(2);
        print(t.length);
        attempt(()=>{(t as any).length=7;});
        print(t.length);`,
      get: `
        print(t.get(0));
        attempt(()=>t.get(2));
        attempt(()=>t.get(-1));
        attempt(()=>t.get(NaN));
        t.set(0,'ok');
        print(wasm.Table.prototype.get.call(t,0));`,
      set: `
        const value={n:7};
        t.set(1,value);
        print(t.get(1)===value);
        attempt(()=>t.set(2,value));
        t.set(1);
        print(t.get(1));`,
      grow: `
        t.set(0,'first');
        const x={};
        print(t.grow(2,x),t.length,t.get(0),t.get(2)===x,t.get(3)===x);
        attempt(()=>t.grow(1));
        print(t.length,t.grow(0));
        const u=new wasm.Table({element:'externref',initial:1});
        print(u.grow({valueOf(){u.grow(1,'inner');return 1;}} as any,'outer'),u.get(1),u.get(2));`
    }
  );
  group("WebAssembly.TableDescriptor", setup, {
    element: `
      const t=new wasm.Table({element:'anyfunc',initial:1});
      print(t.get(0));
      attempt(()=>t.set(0,()=>3));
      print(t.get(0));
      attempt(()=>new wasm.Table({element:'i32' as any,initial:1}));`,
    initial: `
      const o:WebAssembly.TableDescriptor={element:'externref',initial:0};
      const t=new wasm.Table(o);
      o.initial=2;
      print(t.length,new wasm.Table(o).length);
      o.initial=-1;
      attempt(()=>new wasm.Table(o));`,
    maximum: `
      attempt(()=>new wasm.Table({element:'anyfunc',initial:2,maximum:1}));
      const t=new wasm.Table({element:'anyfunc',initial:0,maximum:1});
      print(t.grow(1),t.get(0));
      attempt(()=>t.grow(1));
      print(t.length);`
  });

  run(
    "WebAssembly.Memory.prototype",
    setup +
      `
        const m=new wasm.Memory({initial:1,maximum:2});
        print(Object.getPrototypeOf(m)===wasm.Memory.prototype,
          wasm.Memory.prototype.constructor===wasm.Memory,Object.prototype.toString.call(m));
        attempt(()=>wasm.Memory.prototype.grow.call({},1));
        print(wasm.Memory.prototype.grow.call(m,1),m.buffer.byteLength);`
  );
  // The pinned DOM declarations still type the index parameters as number.
  run(
    "WebAssembly.TableDescriptor.address",
    setup +
      `
        const t=new (wasm.Table as any)({element:'externref',initial:1n,maximum:3n,address:'i64'});
        print(typeof t.length,String(t.length));
        attempt(()=>t.get(0));
        t.set(0n,'item');
        print(t.get(0n),typeof t.grow(1n),String(t.length));
        attempt(()=>t.get(18446744073709551615n));
        attempt(()=>t.get(18446744073709551616n));`
  );
  run(
    "WebAssembly.MemoryDescriptor.address",
    setup +
      `
        const m=new (wasm.Memory as any)({initial:1n,maximum:3n,address:'i64'});
        print(m.buffer.byteLength);
        attempt(()=>m.grow(1));
        print(typeof m.grow(1n),m.buffer.byteLength);`
  );
}

export function wasmExceptions(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const wasm=window.WebAssembly;
 const attempt=(fn:()=>unknown)=>{try{print(fn());}catch(e){print((e as Error).name);}};`;
  for (const name of ["CompileError", "LinkError", "RuntimeError"]) {
    const error = setup + `const C=wasm.${name};const e=new C('bad input');`;
    run(
      "WebAssembly." + name,
      error +
        `
   print(e.name,e.message,String(e),e instanceof C,e instanceof Error);
   const other=C('second');print(other!==e,other.name,other.message,other instanceof C);
   const cause={reason:42};const extended=new (C as any)('failed',{cause});
   print(extended.cause===cause,Object.hasOwn(new C(),'message'),Object.keys(e).length);`
    );
    run(
      "WebAssembly." + name + ".prototype",
      error +
        `
   print(Object.getPrototypeOf(e)===C.prototype,C.prototype.constructor===C,
     Object.getPrototypeOf(C.prototype)===Error.prototype,C.prototype.name,C.prototype.message==='');
   print(Object.hasOwn(e,'name'),Object.hasOwn(e,'message'),Object.prototype.toString.call(e));`
    );
  }
  const tag =
    setup +
    `const tag=new wasm.Tag({parameters:['i32','i64','f32','f64','externref']});`;
  const payload =
    tag +
    `const obj={v:1};const args=[4294967297,18446744073709551615n,16777217,-0,obj];
 const ex=new wasm.Exception(tag,args);`;
  run(
    "WebAssembly.Tag",
    tag +
      `
 print(tag instanceof wasm.Tag,tag!==new wasm.Tag({parameters:[]}));
 attempt(()=>Reflect.apply(wasm.Tag,null,[{parameters:[]}]));
 attempt(()=>new wasm.Tag({parameters:['bad' as never]}));
 attempt(()=>new wasm.Tag({} as never));`
  );
  run(
    "WebAssembly.Tag.prototype",
    tag +
      `print(Object.getPrototypeOf(tag)===wasm.Tag.prototype,
 wasm.Tag.prototype.constructor===wasm.Tag,Object.prototype.toString.call(tag));`
  );
  run(
    "WebAssembly.TagType.parameters",
    setup +
      `
 const desc:WebAssembly.TagType={parameters:['i32']};const a=new wasm.Tag(desc);
 desc.parameters[0]='externref';const b=new wasm.Tag(desc);
 print(new wasm.Exception(a,[4.5]).getArg(a,0),new wasm.Exception(b,[4.5]).getArg(b,0));
 attempt(()=>new wasm.Tag({parameters:undefined} as never));`
  );
  run(
    "WebAssembly.JSTag",
    setup +
      `const tag=wasm.JSTag;print(tag instanceof wasm.Tag,tag===wasm.JSTag);
 const a=new wasm.Tag({parameters:['externref']});print(new wasm.Exception(a,[null]).is(tag));
 attempt(()=>new wasm.Exception(tag,[42]));`
  );
  run(
    "WebAssembly.Exception",
    payload +
      `
 try{throw ex;}catch(e){print(e===ex,e instanceof wasm.Exception,e instanceof Error);}
 attempt(()=>new wasm.Exception(tag,[]));attempt(()=>new wasm.Exception(tag,[1,2,3,4,5]));
 attempt(()=>new wasm.Exception({} as never,[]));attempt(()=>new wasm.Exception(new wasm.Tag({parameters:[]}),[1]));`
  );
  group("WebAssembly.Exception", payload, {
    prototype: `print(Object.getPrototypeOf(ex)===wasm.Exception.prototype,wasm.Exception.prototype.constructor===wasm.Exception,
 Object.prototype.toString.call(ex));attempt(()=>wasm.Exception.prototype.is.call({},tag));`,
    is: `const other=new wasm.Tag({parameters:['i32','i64','f32','f64','externref']});
 print(ex.is(tag),ex.is(other),ex.is(wasm.JSTag));attempt(()=>ex.is({} as never));`,
    getArg: `args[0]=2;args[4]={v:2};print(ex.getArg(tag,0),String(ex.getArg(tag,1)),ex.getArg(tag,2),Object.is(ex.getArg(tag,3),-0),ex.getArg(tag,4)===obj);
 attempt(()=>ex.getArg(tag,5));attempt(()=>ex.getArg(tag,-1));attempt(()=>ex.getArg(new wasm.Tag({parameters:[]}),0));
 attempt(()=>ex.getArg(tag,1.5));attempt(()=>ex.getArg(tag,NaN));`,
    stack: `print(typeof ex.stack);const traced=new wasm.Exception(tag,args,{traceStack:true});print(typeof traced.stack,Boolean(traced.stack),traced.stack===traced.stack);`
  });
  run(
    "WebAssembly.ExceptionOptions.traceStack",
    tag +
      `const args=[1,2n,3,4,null];
 const options:WebAssembly.ExceptionOptions={traceStack:false};const first=new wasm.Exception(tag,args,options);
 options.traceStack=true;const next=new wasm.Exception(tag,args,options);print(typeof first.stack,typeof next.stack,Boolean(next.stack));`
  );
}
