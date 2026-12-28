import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// A finite, local stream keeps message parsing and delivery independent of a server.
export function messaging(p: Probes) {
  socketStatics(p);
  socketFailure(p);
  const { run, group } = browserProbes(p);
  const url = `data:text/event-stream,${encodeURIComponent(": skip\r\nid: 17\r\ndata: red\r\ndata: blue\r\n\r\ndata: second\n\n")}`;
  const source = `const url=${JSON.stringify(url)},s=new EventSource(url);`;
  const close = `s.close();`;
  group("EventSource", source, {
    prototype: `print(Object.getPrototypeOf(s)===EventSource.prototype,EventSource.prototype.constructor===EventSource);${close}`,
    url: `print(s.url===url);${close}print(s.url===url);`,
    withCredentials: `const other=new EventSource(url,{withCredentials:true});print(s.withCredentials,other.withCredentials);${close}other.close();`,
    close: `print(s.readyState);s.close();print(s.readyState,s.close(),s.readyState);`,
    CONNECTING: `print(EventSource.CONNECTING,s.readyState===EventSource.CONNECTING);${close}`,
    CLOSED: `print(s.readyState===EventSource.CLOSED);${close}print(EventSource.CLOSED,s.readyState===EventSource.CLOSED);`
  });
  run(
    "EventSource",
    source +
      `print(s instanceof EventSource,s instanceof EventTarget,Object.prototype.toString.call(s));${close}`
  );
  run(
    "EventSourceInit.withCredentials",
    `const opts={withCredentials:true};const s=new EventSource(${JSON.stringify(url)},opts);opts.withCredentials=false;print(s.withCredentials);s.close();`
  );
  const open = `const opened=new Promise<Event>(resolve=>{s.onopen=resolve;});const e=await opened;`;
  run(
    "EventSource.OPEN",
    source + open + `print(EventSource.OPEN,s.readyState===EventSource.OPEN);${close}`,
    true
  );
  run(
    "EventSource.readyState",
    source +
      `print(s.readyState);` +
      open +
      `print(s.readyState);${close}print(s.readyState);`,
    true
  );
  const listener = `let n=0;const count=()=>{n++};s.addEventListener('message',count);`;
  for (const key of ["addEventListener", "removeEventListener"]) {
    run(
      "EventSource." + key,
      source +
        listener +
        `s.${key}('message',count);const e=await new Promise<MessageEvent>(resolve=>s.addEventListener('message',resolve,{once:true}));s.close();print(n,e.lastEventId,e.data);`,
      true
    );
  }
  for (const name of ["open", "message", "error"]) {
    const setup =
      name === "error"
        ? `const s=new EventSource('data:text/plain,wrong-type');`
        : source;
    const type = name === "message" ? "MessageEvent" : "Event";
    const details =
      name === "message"
        ? `print(e.data,e.lastEventId,e.origin);`
        : `print(e.bubbles,e.cancelable);`;
    const check = `s.close();print(e.type,e.target===s,e instanceof ${type});${details}`;
    run(
      "EventSource.on" + name,
      setup +
        `const e=await new Promise<${type}>(resolve=>{s.on${name}=resolve;});` +
        check,
      true
    );
    run(
      "EventSourceEventMap." + name,
      setup +
        `const e=await new Promise<${type}>(resolve=>s.addEventListener('${name}',resolve,{once:true}));` +
        check,
      true
    );
  }
  run(
    "AbortSignal.timeout",
    `const s=AbortSignal.timeout(0);print(s.aborted,s.reason);const e=await new Promise<Event>(resolve=>s.addEventListener('abort',resolve,{once:true}));print(e.target===s,s.aborted,s.reason.name);try{s.throwIfAborted();}catch(err){print(err===s.reason);}try{AbortSignal.timeout(-1);}catch(err){print((err as Error).name);}`,
    true
  );
  const code = `onmessage=e=>postMessage([self.name,e.data.x+1]);`;
  const make = (body: string, options = "{}") =>
    `const url=URL.createObjectURL(new Blob([${JSON.stringify(body)}],{type:'text/javascript'}));const w=new Worker(url,${options});`;
  const worker = make(code);
  const finish = `w.terminate();URL.revokeObjectURL(url);`;
  const post = `const msg=new Promise<MessageEvent>((resolve,reject)=>{w.onmessage=resolve;w.onerror=reject});const payload={x:6};w.postMessage(payload);payload.x=0;const e=await msg;print(e.data.join(),e.target===w);w.terminate();`;
  run(
    "Worker",
    worker +
      `print(w instanceof Worker,w instanceof EventTarget,Object.prototype.toString.call(w));${finish}`
  );
  run(
    "Worker.prototype",
    worker +
      `print(Object.getPrototypeOf(w)===Worker.prototype,Worker.prototype.constructor===Worker);${finish}`
  );
  run("Worker.postMessage", worker + post + `URL.revokeObjectURL(url);`, true);
  run(
    "WorkerOptions.name",
    make(code, "{name:'counter'}") + post + `URL.revokeObjectURL(url);`,
    true
  );
  const moduleUrl = `data:text/javascript,${encodeURIComponent("export {};self.onmessage=e=>postMessage([import.meta.url===self.location.href,typeof this,e.data.x]);")}`;
  run(
    "WorkerOptions.type",
    `const url=${JSON.stringify(moduleUrl)};try{Reflect.construct(Worker,[url,{type:'invalid'}]);}catch(e){print((e as Error).name);}const w=new Worker(url,{type:'module'});` +
      post,
    true
  );
  run(
    "Worker.terminate",
    worker +
      `let count=0;w.onmessage=()=>count++;w.postMessage({x:1});print(w.terminate(),w.terminate());w.postMessage({x:2});await new Promise<void>(resolve=>setTimeout(resolve,0));print(count);URL.revokeObjectURL(url);`,
    true
  );
  for (const key of ["addEventListener", "removeEventListener"]) {
    run(
      "Worker." + key,
      worker +
        `let n=0;const count=()=>n++;w.addEventListener('message',count);w.${key}('message',count);const reply=new Promise<MessageEvent>((resolve,reject)=>{w.onerror=reject;w.addEventListener('message',resolve,{once:true})});w.postMessage({x:1});const e=await reply;print(n,e.data[1],e.target===w);${finish}`,
      true
    );
  }
  const broken = make(`throw new Error('exception-from-inside');`);
  for (const key of ["onerror", "addEventListener", "removeEventListener", "error"]) {
    const name =
      key === "error" ? "AbstractWorkerEventMap.error" : `AbstractWorker.${key}`;
    const count = key.endsWith("EventListener")
      ? `w.addEventListener('error',count);w.${key}('error',count);`
      : "";
    const listen =
      key === "onerror"
        ? "w.onerror=handle;"
        : "w.addEventListener('error',handle,{once:true});";
    run(
      name,
      broken +
        `let n=0;const count=()=>n++;${count}const e=await new Promise<ErrorEvent>(resolve=>{const handle=(event:ErrorEvent)=>{event.preventDefault();resolve(event);};${listen}});print(e.type,e.target===w,e instanceof ErrorEvent,e.defaultPrevented,n,e.message.includes('exception-from-inside'));${finish}`,
      true
    );
  }
  for (const name of ["FormData", "URLSearchParams"]) {
    run(
      name + "Iterator.[Symbol.iterator]",
      `const data=new ${name}();data.append('x','1');data.append('x','2');const iter=data.entries();const same=iter[Symbol.iterator]();print(iter===same,iter.next().value!.join(),same.next().value!.join(),iter.next().done);`
    );
  }
}

// Both invalid URLs must be rejected before a connection is opened.
function socketStatics(p: Probes) {
  const { run } = browserProbes(p);
  const start = `const S=window.WebSocket;`;
  run(
    "WebSocket",
    start +
      `print(S.name,S.length,Object.getPrototypeOf(S)===EventTarget);
    try{Reflect.construct(S,[])}catch(e){print((e as Error).name)}
    for(const url of ['data:text/plain,invalid','ws://127.0.0.1/#fragment']){
      try{new S(url);print('accepted')}catch(e){print((e as Error).name,e instanceof DOMException)}
    }`
  );
  run(
    "WebSocket.prototype",
    start +
      `const p=S.prototype;
    print(p.constructor===S,Object.getPrototypeOf(p)===EventTarget.prototype,Object.prototype.toString.call(p));`
  );
  for (const key of ["CONNECTING", "OPEN", "CLOSING", "CLOSED"]) {
    run(
      "WebSocket." + key,
      start +
        `for(const target of [S,S.prototype]){
      const d=Object.getOwnPropertyDescriptor(target,'${key}')!;
      print(d.value,d.writable,d.configurable,d.enumerable,Reflect.set(target,'${key}',77));
    }`
    );
  }
}

// Loopback port zero cannot host a listener. Check the real failure path
// without depending on DNS, a server process or a particular free port.
function socketFailure(p: Probes) {
  const { run } = browserProbes(p);
  const socket = `const s=new WebSocket('ws://127.0.0.1:0/not-open?test=1');`;
  const closed = `const e=await new Promise<CloseEvent>(resolve=>s.addEventListener('close',resolve,{once:true}));`;
  for (const [name, probe] of Object.entries({
    url: `const first=s.url;${closed}print(first,s.url===first);`,
    readyState: `print(s.readyState===WebSocket.CONNECTING);${closed}print(s.readyState===WebSocket.CLOSED,e.wasClean);`,
    protocol: `print(s.protocol==='');${closed}print(s.protocol==='');`,
    extensions: `print(s.extensions==='');${closed}print(s.extensions==='');`,
    send: `try{s.send('early');print('sent');}catch(e){print((e as Error).name,e instanceof DOMException);} ${closed}print(e.code);`,
    onerror: `const events:string[]=[];s.onerror=e=>events.push(e.type,String(e.target===s));${closed}print(events.join(','),e.code);`,
    onclose: `const e=await new Promise<CloseEvent>(resolve=>s.onclose=resolve);print(e.target===s,e.code,e.wasClean,e.reason==='');`,
    addEventListener: `const events:string[]=[];for(const name of ['error','close'])s.addEventListener(name,e=>events.push(e.type));${closed}print(events.join(','),e.code);`,
    removeEventListener: `let count=0;const removed=()=>{count+=10;};s.addEventListener('error',removed);s.addEventListener('error',()=>count++);s.removeEventListener('error',removed);${closed}print(count,e.type);`,
    binaryType: `print(s.binaryType);s.binaryType='arraybuffer';s.binaryType='invalid' as BinaryType;print(s.binaryType);s.binaryType='blob';${closed}print(s.binaryType);`,
    bufferedAmount: `print(s.bufferedAmount);${closed}s.send('λ\\0');print(s.bufferedAmount);s.send(new Uint16Array([1,2,3]).subarray(1));print(s.bufferedAmount);s.send(new ArrayBuffer(3));s.send(new Blob(['λ']));print(s.bufferedAmount);`,
    close: `for(const code of [999,1001,2999,5000,3000]){try{s.close(code,'λ'.repeat(62));}catch(err){print((err as Error).name,err instanceof DOMException,s.readyState);}}s.close(4999,'λ'.repeat(61)+'a');print(s.readyState);s.close();${closed}print(e.code,e.reason,e.wasClean,s.readyState);`,
    onopen: `let seen='';print(s.onopen===null);s.onopen=()=>seen+='old';s.onopen=e=>seen+=e.type;s.dispatchEvent(new Event('open'));s.onopen=null;s.dispatchEvent(new Event('open'));${closed}print(seen,e.code);`,
    onmessage: `let seen='';print(s.onmessage===null);s.onmessage=e=>seen+=e.data;s.dispatchEvent(new MessageEvent('message',{data:'λ'}));s.onmessage=null;s.dispatchEvent(new MessageEvent('message',{data:'x'}));${closed}print(seen,e.code);`
  })) {
    run("WebSocket." + name, socket + probe, true);
  }
  // Test explicit handler dispatch separately from network delivery.
  for (const [name, probe] of Object.entries({
    close: `s.addEventListener('close',e=>print(e instanceof CloseEvent,e.target===s,e.code,e.reason,e.wasClean,s.readyState));`,
    error: `s.addEventListener('error',e=>print(e instanceof Event,e.target===s,e.type,s.readyState));`,
    open: `s.addEventListener('open',e=>print(e instanceof Event,e.target===s,e.type),{once:true});s.dispatchEvent(new Event('open'));s.dispatchEvent(new Event('open'));`,
    message: `s.addEventListener('message',e=>print(e instanceof MessageEvent,e.target===s,e.data),{once:true});s.dispatchEvent(new MessageEvent('message',{data:'abc'}));s.dispatchEvent(new MessageEvent('message',{data:'again'}));`
  })) {
    run("WebSocketEventMap." + name, socket + probe + closed + `print(e.code);`, true);
  }
}
