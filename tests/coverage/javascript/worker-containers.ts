import type { secureBrowser } from "./secure-browser.ts";

const start = `const workers=window.navigator.serviceWorker;`;
// The top-level loopback document has a registration client. Its initial blank iframe does not.
const client = `const workers=window.parent.navigator.serviceWorker;`;
const listen = `let calls=0;const handler=(e:Event)=>{if(e.target===workers)calls++;};workers.addEventListener('controllerchange',handler);`;
const dispatch = `workers.dispatchEvent(new window.Event('controllerchange'));print(calls);`;

export function workerContainers({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "Navigator.serviceWorker",
    start +
      `print(workers===window.navigator.serviceWorker,workers instanceof window.ServiceWorkerContainer);`
  );
  group("ServiceWorkerContainer", start, {
    "": `print(workers instanceof window.ServiceWorkerContainer,workers instanceof window.EventTarget);`,
    prototype: `print(Object.getPrototypeOf(workers)===window.ServiceWorkerContainer.prototype,workers.constructor===window.ServiceWorkerContainer);`,
    controller: `print(workers.controller===null,workers===window.navigator.serviceWorker);`
  });
  group("ServiceWorkerContainer", client, {
    getRegistration: `const registration=await workers.getRegistration(window.origin+'/article');print(registration===undefined);`,
    getRegistrations: `const registrations=await workers.getRegistrations();print(Array.isArray(registrations),registrations.length);`,
    ready: `const ready=workers.ready;print(ready===workers.ready,typeof ready.then==='function');`,
    register: `const url=window.URL.createObjectURL(new window.Blob(['self.skipWaiting()'],{type:'text/javascript'}));try{const request=workers.register(url);try{await request;}catch(e){print((e as Error).name,(await workers.getRegistrations()).length);}}finally{window.URL.revokeObjectURL(url);}`,
    startMessages: `workers.startMessages();workers.startMessages();print(workers.controller===null,workers.onmessage===null);`,
    addEventListener: listen + dispatch,
    removeEventListener:
      listen + `workers.removeEventListener('controllerchange',handler);` + dispatch
  });
  // Exercise DOM listener wiring on the native container without an installed worker.
  for (const name of ["controllerchange", "message", "messageerror"]) {
    const event =
      name === "controllerchange"
        ? `new window.Event('controllerchange')`
        : `new window.MessageEvent('${name}',{data:'test',origin:window.origin})`;
    run(
      "ServiceWorkerContainer.on" + name,
      start +
        `let calls=0;workers.on${name}=e=>{if(e.target===workers)calls++;};workers.dispatchEvent(${event});workers.on${name}=null;workers.dispatchEvent(${event});print(calls,workers.on${name}===null);`
    );
    run(
      "ServiceWorkerContainerEventMap." + name,
      start +
        `workers.addEventListener('${name}',(e:ServiceWorkerContainerEventMap['${name}'])=>print(e.type,e.target===workers,${name === "controllerchange" ? "e.bubbles" : "e.data,e.origin===window.origin"}),{once:true});workers.dispatchEvent(${event});`
    );
  }
}
