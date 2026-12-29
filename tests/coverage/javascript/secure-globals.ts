import type { secureBrowser } from "./secure-browser.ts";

const worker = `const url=window.URL.createObjectURL(new window.Blob(["self.onconnect=e=>{const p=e.ports[0];p.onmessage=m=>{p.postMessage(m.data+1);p.close();self.close();};}"],{type:'text/javascript'}));try{const worker=new window.SharedWorker(url);let timer=0;try{`;
const message = `const result=new Promise<MessageEvent>((resolve,reject)=>{timer=window.setTimeout(()=>reject(Error('no shared worker reply')),4000);worker.onerror=reject;worker.port.onmessage=resolve;});worker.port.postMessage(6);const event=await result;`;
const end = `}finally{window.clearTimeout(timer);worker.port.close();}}finally{window.URL.revokeObjectURL(url);}`;

export function secureGlobals({ group, run }: ReturnType<typeof secureBrowser>) {
  run(
    "caches",
    `const store=globalThis.caches;try{await store.open('global');print(store===window.caches,await store.has('global'));}finally{await store.delete('global');}`
  );
  run(
    "cookieStore",
    `const store=globalThis.cookieStore;try{await store.set('entry','value');print(store===window.cookieStore,(await store.get('entry'))!.value);}finally{await store.delete('entry');}`
  );
  group(
    "SharedWorker",
    worker,
    {
      port:
        message +
        `print(event.data,event.target===worker.port,worker.port instanceof window.MessagePort);`,
      prototype:
        message +
        `print(event.data,Object.getPrototypeOf(worker)===window.SharedWorker.prototype,worker.constructor===window.SharedWorker);`
    },
    end
  );
  const broken = `const url=window.URL.createObjectURL(new window.Blob(['throw Error("initialization failed")'],{type:'text/javascript'}));try{const worker=new window.SharedWorker(url);let timer=0;try{let calls=0;const listen=(e:Event)=>{e.preventDefault();calls++;};worker.addEventListener('error',listen);`;
  const failed = `const error=await new Promise<Event>((resolve,reject)=>{timer=window.setTimeout(()=>reject(Error('no shared worker error')),4000);worker.onerror=e=>{e.preventDefault();resolve(e);};});print(calls,error.type,error.target===worker);`;
  group(
    "SharedWorker",
    broken,
    {
      addEventListener: failed,
      removeEventListener: `worker.removeEventListener('error',listen);` + failed
    },
    end
  );
  for (const type of [
    "devicemotion",
    "deviceorientation",
    "deviceorientationabsolute",
    "pointerrawupdate"
  ]) {
    const name = "on" + type;
    const event =
      type === "devicemotion"
        ? `new window.DeviceMotionEvent('${type}')`
        : type.startsWith("deviceorientation")
          ? `new window.DeviceOrientationEvent('${type}',{alpha:45})`
          : `new window.PointerEvent('${type}',{pointerId:5})`;
    run(
      name,
      `const old=globalThis.${name};try{let calls=0;globalThis.${name}=e=>{if(e.target===window&&e.type==='${type}')calls++;};window.dispatchEvent(${event});globalThis.${name}=null;window.dispatchEvent(${event});print(calls,window.${name}===null);}finally{globalThis.${name}=old;}`
    );
  }
}
