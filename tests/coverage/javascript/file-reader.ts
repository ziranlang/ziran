import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function fileReaders(p: Probes) {
  const { run } = browserProbes(p);
  const base = `const R=window.FileReader;const r=new R();const data=new window.Blob(['abc']);`;
  const done = `const done=new Promise<void>(resolve=>{r.addEventListener('loadend',()=>resolve(),{once:true});});`;
  const start = base + done;
  run(
    "FileReader",
    base +
      `print(r instanceof R,r instanceof window.EventTarget,r.readyState,r.result,r.error);try{Reflect.apply(R,null,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "FileReader.prototype",
    base +
      `print(Object.getPrototypeOf(r)===R.prototype,Object.getPrototypeOf(R.prototype)===window.EventTarget.prototype,Object.prototype.toString.call(r));try{R.prototype.abort.call({});}catch(e){print((e as Error).name);}`
  );
  for (const name of ["EMPTY", "LOADING", "DONE"]) {
    run(
      "FileReader." + name,
      start +
        `print(R.${name},r.${name},r.readyState===r.${name});r.readAsText(data);print(r.readyState===r.${name});await done;print(r.readyState===r.${name});`,
      true
    );
  }
  run(
    "FileReader.readyState",
    start +
      `print(r.readyState);r.readAsText(data);print(r.readyState);try{r.readAsArrayBuffer(data);}catch(e){print((e as Error).name);}await done;print(r.readyState,r.result);`,
    true
  );
  run(
    "FileReader.result",
    start +
      `r.readAsText(data);print(r.result);await done;print(r.result);const again=new Promise<void>(resolve=>{r.onloadend=()=>resolve();});r.readAsText(new window.Blob(['next']));print(r.result);await again;print(r.result);r.abort();print(r.readyState,r.result);`,
    true
  );
  run(
    "FileReader.error",
    start +
      `print(r.error);r.readAsText(data);r.abort();print(r.error?.name,r.readyState);const again=new Promise<void>(resolve=>{r.onloadend=()=>resolve();});r.readAsText(data);print(r.error);await again;print(r.error,r.result);`,
    true
  );
  run(
    "FileReader.abort",
    base +
      `const order:string[]=[];r.onabort=()=>order.push('abort');r.onloadend=()=>order.push('end');r.onload=()=>order.push('load');r.abort();print(r.readyState,r.error);r.readAsText(data);r.abort();print(r.readyState,r.result,r.error?.name,order.join());r.abort();await new Promise<void>(resolve=>window.setTimeout(resolve,0));print(order.join());`,
    true
  );
  for (const name of ["addEventListener", "removeEventListener"]) {
    run(
      "FileReader." + name,
      start +
        `let n=0;const count=()=>n++;r.addEventListener('load',count);r.addEventListener('load',count);${name === "removeEventListener" ? `r.removeEventListener('load',count);` : ""}r.readAsText(data);await done;print(n,r.result);`,
      true
    );
  }
  for (const name of ["loadstart", "progress", "load", "loadend", "abort"]) {
    const action = `r.readAsText(data);${name === "abort" ? "r.abort();" : ""}await done;print(seen);`;
    const observe = `seen++;print(e.type,e.target===r,e.currentTarget===r,e instanceof window.ProgressEvent,e.isTrusted,r.readyState,e.lengthComputable,e.loaded,e.total);`;
    if (name === "loadend") {
      run(
        "FileReader.onloadend",
        base +
          `print(r.onloadend===null);await new Promise<void>(resolve=>{r.onloadend=function(e){print(this===r);let seen=0;${observe}resolve();};r.readAsText(data);});`,
        true
      );
      run(
        "FileReaderEventMap.loadend",
        base +
          `await new Promise<void>(resolve=>{r.addEventListener('loadend',(e:FileReaderEventMap['loadend'])=>{let seen=0;${observe}resolve();},{once:true});r.readAsText(data);});`,
        true
      );
      continue;
    }
    run(
      "FileReader.on" + name,
      start +
        `let seen=0;print(r.on${name}===null);r.on${name}=function(e){print(this===r);${observe}};` +
        action,
      true
    );
    run(
      "FileReaderEventMap." + name,
      start +
        `let seen=0;r.addEventListener('${name}',(e:FileReaderEventMap['${name}'])=>{${observe}},{once:true});` +
        action,
      true
    );
  }
  const bytes = `const blob=new window.Blob([new Uint8Array([0,65,128,255])],{type:'application/test'});`;
  run(
    "FileReader.readAsArrayBuffer",
    start +
      bytes +
      `r.readAsArrayBuffer(blob);await done;print(r.result instanceof ArrayBuffer,[...new Uint8Array(r.result as ArrayBuffer)].join());`,
    true
  );
  run(
    "FileReader.readAsBinaryString",
    start +
      bytes +
      `r.readAsBinaryString(blob);await done;const s=r.result as string;print(s.length,s.charCodeAt(0),s.charCodeAt(1),s.charCodeAt(2),s.charCodeAt(3));`,
    true
  );
  run(
    "FileReader.readAsDataURL",
    start +
      bytes +
      `r.readAsDataURL(blob);await done;print(r.result);const again=new Promise<void>(resolve=>{r.onloadend=()=>resolve();});r.readAsDataURL(new window.Blob([]));await again;print(r.result);`,
    true
  );
  run(
    "FileReader.readAsText",
    base +
      `const read=async (bytes:number[],label?:string,type='')=>{const blob=new window.Blob([new Uint8Array(bytes)],{type});${done}r.readAsText(blob,label);await done;print(r.result);};await read([65,195,169]);await read([128,233],'windows-1252');await read([255,254,65,0,233,0],'utf-8');await read([239,187,191,98],'windows-1252');await read([254,255,0,65,0,66]);await read([233],undefined,'text/plain;charset=iso-8859-1');`,
    true
  );

  // Only the error listener contract is exercised here. In-memory blobs have no failing backing store.
  const sendError = `r.dispatchEvent(new window.ProgressEvent('error',{loaded:1,total:4,lengthComputable:true}));`;
  run(
    "FileReader.onerror",
    base +
      `const order:string[]=[];print(r.onerror===null);r.onerror=function(e){order.push(e.type);print(this===r,e.target===r,e.loaded,e.total);};r.addEventListener('error',()=>order.push('listener'));${sendError}r.onerror=null;${sendError}print(order.join(','),r.error);`
  );
  run(
    "FileReaderEventMap.error",
    base +
      `let hits=0;r.addEventListener('error',(e:FileReaderEventMap['error'])=>{hits++;print(e.target===r,e.currentTarget===r,e.type,e.lengthComputable,e.loaded,e.total,e.isTrusted);},{once:true});${sendError}${sendError}print(hits);`
  );
}
