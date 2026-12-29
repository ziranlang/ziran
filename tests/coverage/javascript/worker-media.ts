import type { browserProbes } from "./browser.ts";

export function workerMedia({ run }: ReturnType<typeof browserProbes>) {
  const start = `const url=URL.createObjectURL(new Blob(["const source=new MediaSource();const h=source.handle;self.postMessage(h,[h]);"],{type:'text/javascript'}));const worker=new window.Worker(url);try{const h=await new Promise<MediaSourceHandle>((resolve,reject)=>{const timeout=window.setTimeout(()=>reject(Error('missing handle')),5000);worker.onmessage=e=>{window.clearTimeout(timeout);resolve(e.data);};worker.onerror=e=>reject(Error(e.message));});`;
  const finish = `}finally{worker.terminate();URL.revokeObjectURL(url);}`;
  run(
    "MediaSourceHandle",
    start +
      `const v=document.createElement('video');print(Reflect.set(v,'srcObject',h),h instanceof window.MediaSourceHandle,Reflect.get(v,'srcObject')===h);v.srcObject=null;` +
      finish,
    true
  );
  run(
    "MediaSourceHandle.prototype",
    start +
      `print(Object.getPrototypeOf(h)===window.MediaSourceHandle.prototype,h.constructor===window.MediaSourceHandle);` +
      finish,
    true
  );
}
