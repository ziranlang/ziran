import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function windowTasks(p: Probes) {
  windowBindings(p);
  const { run } = browserProbes(p);
  run(
    "atob",
    `print(atob(' YW Jj\\n'), atob('AP8=').charCodeAt(1));try{atob('!');}catch(e){print((e as Error).name);}`
  );
  run(
    "btoa",
    `print(btoa('abc'),btoa(String.fromCharCode(0,255)));try{btoa('π');}catch(e){print((e as Error).name);}`
  );
  run(
    "structuredClone",
    `const a={n:7};const b=structuredClone([a,a]);a.n=2;print(b[0].n,b[0]===b[1],b[0]!==a);try{structuredClone(()=>0);}catch(e){print((e as Error).name);}`
  );
  run(
    "queueMicrotask",
    `const order=[1];await new Promise<void>(resolve=>{queueMicrotask(()=>order.push(3));queueMicrotask(()=>{order.push(4);resolve();});order.push(2);});print(order.join());`,
    true
  );
  run(
    "setTimeout",
    `const items:string[]=[];await new Promise<void>(resolve=>{setTimeout((a:string,b:string)=>{items.push(a+b);resolve();},0,'on','ce');items.push('now');});print(items.join());`,
    true
  );
  run(
    "setInterval",
    `let count=0;await new Promise<void>(resolve=>{const id=setInterval(()=>{if(++count===2){clearInterval(id);resolve();}},1);});print(count);`,
    true
  );
  for (const kind of ["Interval", "Timeout"]) {
    run(
      "clear" + kind,
      `let n=0;const id=set${kind}(()=>n++,0);clear${kind}(id);clear${kind}(id);await new Promise<void>(resolve=>setTimeout(resolve,4));print(n);`,
      true
    );
  }
  for (const prefix of ["", "window."]) {
    const owner = prefix ? "Window." : "";
    const scope = prefix ? "WindowOrWorkerGlobalScope." : "";
    const frames = prefix ? "AnimationFrameProvider." : "";
    const request = prefix + "requestAnimationFrame";
    run(
      frames + "requestAnimationFrame",
      `let sync=true;const stamp=await new Promise<number>(resolve=>{${request}(t=>{print(sync);resolve(t);});sync=false;});print(Number.isFinite(stamp),stamp>=0);`,
      true
    );
    run(
      frames + "cancelAnimationFrame",
      `let fired=0;const id=${request}(()=>fired++);${prefix}cancelAnimationFrame(id);await new Promise<number>(resolve=>${request}(resolve));print(fired);`,
      true
    );
    const idle = prefix + "requestIdleCallback";
    run(
      owner + "requestIdleCallback",
      `let sync=true;const d=await new Promise<IdleDeadline>(resolve=>{const id=${idle}(resolve);print(typeof id,sync);sync=false;});print(sync,d.didTimeout,typeof d.timeRemaining);`,
      true
    );
    run(
      owner + "cancelIdleCallback",
      `let fired=false;const id=${idle}(()=>{fired=true;});${prefix}cancelIdleCallback(id);await new Promise<IdleDeadline>(resolve=>${idle}(resolve));print(fired);`,
      true
    );
    for (const key of ["captureEvents", "releaseEvents"]) {
      run(
        owner + key,
        `let calls=0;window.addEventListener('sample',()=>calls++);print(${prefix}${key}());window.dispatchEvent(new Event('sample'));print(calls);`
      );
    }
    run(
      scope + "reportError",
      `const err=new Error('probe');let calls=0;window.addEventListener('error',e=>{e.preventDefault();print(e.error===err,e.cancelable);calls++;},{once:true});${prefix}reportError(err);print(calls);`
    );
    run(
      owner + "postMessage",
      `const data={items:[1]};const msg=new Promise<MessageEvent>(resolve=>window.addEventListener('message',resolve,{once:true}));${prefix}postMessage(data,'*');data.items[0]=7;const e=await msg;print(e.source===window,e.data.items[0],e.data!==data,e.ports.length);`,
      true
    );
    run(
      scope + "origin",
      `print(typeof ${prefix}origin,${prefix}origin===window.location.origin);`
    );
    run(
      owner + "originAgentCluster",
      `print(typeof ${prefix}originAgentCluster,${prefix}originAgentCluster===window.originAgentCluster);`
    );
    run(
      scope + "crypto",
      `const a=new Uint16Array(4);print(${prefix}crypto===window.crypto,${prefix}crypto.getRandomValues(a)===a,a.length);`
    );
  }
  const idle = `const d=await new Promise<IdleDeadline>(resolve=>window.requestIdleCallback(resolve));`;
  run(
    "IdleDeadline.didTimeout",
    idle + `print(d.didTimeout,typeof d.didTimeout);`,
    true
  );
  run(
    "IdleDeadline.timeRemaining",
    idle + `const a=d.timeRemaining(),b=d.timeRemaining();print(a>=0,a<=50,b>=0,b<=a);`,
    true
  );
  run(
    "WindowPostMessageOptions.targetOrigin",
    `const msg=new Promise<MessageEvent>(resolve=>window.addEventListener('message',resolve,{once:true}));window.postMessage('skip',{targetOrigin:'https://example.org'});window.postMessage('received',{targetOrigin:'*'});const e=await msg;print(e.data,e.source===window);`,
    true
  );
  run(
    "StructuredSerializeOptions.transfer",
    `const channel=new MessageChannel();const msg=new Promise<MessageEvent>(resolve=>window.addEventListener('message',resolve,{once:true}));window.postMessage('port',{targetOrigin:'*',transfer:[channel.port2]});const e=await msg;const response=new Promise<MessageEvent>(resolve=>{channel.port1.onmessage=resolve;});e.ports[0].postMessage('ok');print(e.ports.length,(await response).data);channel.port1.close();e.ports[0].close();`,
    true
  );
  run(
    "Crypto.getRandomValues",
    `const a=new Int8Array(65536);print(window.crypto.getRandomValues(a)===a);for(const view of [new Float32Array(2),new Uint16Array(32769)]){try{window.crypto.getRandomValues(view);}catch(e){print((e as Error).name);}}`
  );
  run(
    "WindowOrWorkerGlobalScope.isSecureContext",
    `const f=document.createElement('iframe');document.body.appendChild(f);print(typeof window.isSecureContext,window.isSecureContext===f.contentWindow!.isSecureContext);f.remove();`
  );
  run(
    "WorkerOptions.credentials",
    `const url='data:text/javascript,close()';const seen:string[]=[];const opts={get credentials(){seen.push('credentials');return 'omit' as const;},get name(){seen.push('name');return 'worker';},get type(){seen.push('type');return 'classic' as const;}};const w=new Worker(url,opts);w.terminate();print(seen.join());try{const other=Reflect.construct(Worker,[url,{credentials:'never'}]);other.terminate();}catch(e){print((e as Error).name);}`
  );
}

// Limit open() to the current browsing context. Dialog methods run in a
// child without allow-modals so no interactive prompt is shown.
function windowBindings(p: Probes) {
  const { run } = browserProbes(p);
  run(
    "Image",
    `const im=new window.Image(14,9);print(im instanceof window.HTMLImageElement,im.width,im.height,im.ownerDocument===document,im.parentNode===null);im.width=3;print(im.getAttribute('width'),im.height);`
  );
  run(
    "Option",
    `const option=new window.Option('first','key',true,false);print(option instanceof window.HTMLOptionElement,option.text,option.value,option.defaultSelected,option.selected);const b=new window.Option('next');print(b.value,b.hasAttribute('value'),b.selected);`
  );
  run(
    "opener",
    `const f=document.createElement('iframe');document.body.appendChild(f);print(window.opener===null,f.contentWindow!.opener===null,f.contentWindow!.parent===window);`
  );
  run(
    "open",
    `const w=globalThis.open('','_self');print(w===window,w!.document===document);`
  );
  const frame = `const f=document.createElement('iframe');f.setAttribute('sandbox','allow-same-origin');document.body.appendChild(f);const w=f.contentWindow!;`;
  for (const name of ["alert", "confirm", "prompt"]) {
    run(
      "Window." + name,
      frame + `print(w.${name}('hello'),w.document.body.childNodes.length);`
    );
  }
  run(
    "Window.stop",
    frame +
      `const d=w.document;d.body.textContent='before';w.stop();print(d.body.textContent,w.document===d);d.body.append(' after');print(d.body.textContent);`
  );
  run(
    "stop",
    `const root=document.body;const n=document.createElement('i');root.appendChild(n);print(globalThis.stop(),document.body===root,n.isConnected);`
  );
}
