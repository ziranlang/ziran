import { verify } from "./api.ts";

verify(
  [
    "interface/EventSource",
    "constructor/EventSource.EventSource(url, eventSourceInitDict)",
    "EventSource.url",
    "EventSource.withCredentials",
    "EventSource.readyState",
    "EventSource.onmessage",
    "EventSource.onopen",
    "event/EventSource.open",
    "EventSource.close()",
    "const/EventSource.CONNECTING",
    "const/EventSource.OPEN",
    "const/EventSource.CLOSED",
    "dictionary/EventSourceInit",
    "dict-member/EventSourceInit.withCredentials"
  ],
  `const url='data:text/event-stream,data%3Afirst%0A%0Adata%3Alate%0A%0A';const source=new EventSource(url,{withCredentials:true});const started=source.readyState===EventSource.CONNECTING && EventSource.CONNECTING===0;let opened=false;source.onopen=e=>{opened=e.type==='open' && source.readyState===EventSource.OPEN && EventSource.OPEN===1;};source.onmessage=e=>{source.close();print(started && opened && source.url===url && source.withCredentials && e.data==='first' && source.readyState===EventSource.CLOSED && EventSource.CLOSED===2);};`
);
verify(
  [
    "EventSource.onerror",
    "event/Window,WorkerGlobalScope,HTMLElement,EventSource,Worker,SharedWorker,AbstractWorker.error"
  ],
  `const s=new EventSource('data:text/plain,wrong');s.onerror=e=>{print(e.type==='error' && e.target===s && s.readyState===EventSource.CLOSED);s.close();};`
);

function script(code: string) {
  return `const url=URL.createObjectURL(new Blob([${JSON.stringify(code)}],{type:'text/javascript'}));`;
}

function task(ids: string[], code: string, body: string, type = "classic") {
  verify(
    ids,
    script(code) + `const worker=new Worker(url,{name:'task',type:'${type}'});` + body
  );
}

const response = `worker.onmessage=e=>{print(e.data);worker.terminate();URL.revokeObjectURL(url);};`;
task(
  [
    "interface/Worker",
    "constructor/Worker.new Worker(scriptURL, options)",
    "interface/WorkerGlobalScope",
    "interface/DedicatedWorkerGlobalScope",
    "DedicatedWorkerGlobalScope.name",
    "WorkerGlobalScope.self",
    "WorkerGlobalScope.navigator",
    "interface/WorkerNavigator",
    "dictionary/WorkerOptions",
    "dict-member/WorkerOptions.name",
    "dict-member/WorkerOptions.type",
    "enum/WorkerType"
  ],
  `postMessage(self===globalThis && self.name==='task' && import.meta.url===self.location.href && navigator.hardwareConcurrency>0 && navigator.language===navigator.languages[0]);`,
  response,
  "module"
);
task(
  [
    "interface/WorkerLocation",
    "WorkerGlobalScope.location",
    ...[
      "href",
      "hash",
      "origin",
      "protocol",
      "host",
      "hostname",
      "port",
      "pathname",
      "search"
    ].map((k) => "WorkerLocation." + k)
  ],
  `const l=self.location;postMessage([l.href,l.hash,l.origin,l.protocol,l.host,l.hostname,l.port,l.pathname,l.search]);`,
  `worker.onmessage=e=>{const l=new URL(url);print(e.data.join('|')===[l.href,l.hash,l.origin,l.protocol,l.host,l.hostname,l.port,l.pathname,l.search].join('|'));worker.terminate();};`
);
task(
  ["interface/AbstractWorker", "AbstractWorker.onerror"],
  `throw Error('worker failure');`,
  `worker.onerror=e=>{e.preventDefault();print(e.type==='error' && e.message.includes('worker failure'));worker.terminate();};`
);
task(
  ["WorkerGlobalScope.importScripts(...urls)"],
  `importScripts('data:text/javascript,self.counter%3D2','data:text/javascript,self.counter%2B%3D3');postMessage(self.counter===5);`,
  response
);
task(
  ["Worker.terminate()"],
  `onmessage=e=>postMessage(e.data);`,
  `worker.onmessage=e=>{worker.terminate();worker.postMessage('late');print(e.data==='first');};worker.postMessage('first');`
);
task(
  ["DedicatedWorkerGlobalScope.close()"],
  `onmessage=e=>{postMessage(e.data);close();};`,
  `let hits=0;worker.onmessage=e=>{hits+=e.data;setTimeout(()=>{print(hits===1);worker.terminate();},30);};worker.postMessage(1);worker.postMessage(2);`
);
for (const options of [false, true]) {
  const arg = options ? "{transfer:[b]}" : "[b]";
  const sig = options ? "options" : "transfer";
  task(
    [
      `Worker.postMessage(message, ${sig})`,
      `DedicatedWorkerGlobalScope.postMessage(message, ${sig})`
    ],
    `onmessage=e=>{const b=e.data;postMessage(b,${arg});postMessage(b.byteLength);};`,
    `const b=new ArrayBuffer(8);new Uint8Array(b)[3]=71;let received=false;worker.onmessage=e=>{if(typeof e.data==='number'){print(received && e.data===0 && b.byteLength===0);worker.terminate();}else{received=e.data.byteLength===8 && new Uint8Array(e.data)[3]===71;}};worker.postMessage(b,${arg});`
  );
}
verify(
  [
    "interface/SharedWorker",
    "interface/SharedWorkerGlobalScope",
    "constructor/SharedWorker.new SharedWorker(scriptURL, options)",
    "SharedWorkerGlobalScope.name",
    "SharedWorkerGlobalScope.onconnect",
    "event/SharedWorkerGlobalScope.connect",
    "SharedWorker.port"
  ],
  script(
    `onconnect=e=>{e.ports[0].postMessage(e.type==='connect' && self.name==='shared' && e.ports.length===1);};`
  ) +
    `const w=new SharedWorker(url,{name:'shared'});w.port.onmessage=e=>{print(e.data);w.port.close();URL.revokeObjectURL(url);};`
);

verify(
  ["dict-member/WorkerOptions.credentials"],
  script("postMessage(1)") +
    `let invalid=false;try{const w=new Worker(url,{credentials:'invalid'});w.terminate();}catch(e){if(e && typeof e==='object' && 'name'in e)invalid=e.name==='TypeError';}URL.revokeObjectURL(url);print(invalid);`
);
verify(
  ["MessageEventTarget.onmessageerror", "BroadcastChannel.onmessageerror"],
  `const pair=new MessageChannel();const b=new BroadcastChannel('test');let log='';for(const a of [pair.port1,b]){a.onmessageerror=e=>{if(e.target===a)log+=e.data;};a.dispatchEvent(new MessageEvent('messageerror',{data:'x'}));a.onmessageerror=null;a.dispatchEvent(new MessageEvent('messageerror',{data:'y'}));a.close();}pair.port2.close();print(log==='xx');`
);
// Check handler installation and removal separately from host event delivery.
// WHATWG Workers defines ononline and onoffline even where Chromium omits them.
for (const name of [
  "languagechange",
  "rejectionhandled",
  "unhandledrejection",
  "online",
  "offline"
]) {
  task(
    ["WorkerGlobalScope.on" + name],
    `let hits=0;self.on${name}=e=>{if(e.target===self && e.type==='${name}')hits++;};self.dispatchEvent(new Event('${name}'));self.on${name}=null;self.dispatchEvent(new Event('${name}'));postMessage(hits===1);`,
    response
  );
}
verify(
  [
    "event/Window,WorkerGlobalScope.unhandledrejection",
    "event/Window,WorkerGlobalScope.rejectionhandled"
  ],
  `let seen=false;window.onunhandledrejection=e=>{e.preventDefault();seen=e.reason==='fail' && e.promise===p;setTimeout(()=>{p.catch(()=>{});},5);};window.onrejectionhandled=e=>print(seen && e.promise===p && e.reason==='fail');const p=Promise.reject('fail');`
);
verify(
  ["Worklet.addModule(moduleURL, options)"],
  `const c=new OfflineAudioContext(1,128,44100);const source="registerProcessor('gain', class extends AudioWorkletProcessor {process(){return true;}});";const url=URL.createObjectURL(new Blob([source],{type:'text/javascript'}));c.audioWorklet.addModule(url,{credentials:'omit'}).then(()=>{const a=new AudioWorkletNode(c,'gain');print(a.port instanceof MessagePort);});`
);
