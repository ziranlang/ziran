import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Each request has a local payload. No DNS, server clock or network scheduling
// is needed to observe the response, state changes and event order.
export function xmlHttpRequests(p: Probes) {
  const { run } = browserProbes(p);
  const base = `const X=window.XMLHttpRequest;const x=new X();const url='data:text/plain;charset=utf-8,one%00two';`;
  const opened = `x.open('GET',url);`;
  const done = `const done=new Promise<void>(resolve=>x.addEventListener('loadend',()=>resolve(),{once:true}));`;
  const send = `x.send();await done;`;
  const loaded = base + done + opened + send;
  run(
    "XMLHttpRequest",
    base +
      `print(x instanceof X,x instanceof window.XMLHttpRequestEventTarget,x instanceof window.EventTarget);try{Reflect.apply(X,null,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "XMLHttpRequest.prototype",
    base +
      `print(Object.getPrototypeOf(x)===X.prototype,Object.getPrototypeOf(X.prototype)===window.XMLHttpRequestEventTarget.prototype);try{X.prototype.abort.call({});}catch(e){print((e as Error).name);}`
  );
  const states = `const states=[x.readyState];x.addEventListener('readystatechange',()=>states.push(x.readyState));`;
  for (const key of ["UNSENT", "OPENED", "HEADERS_RECEIVED", "LOADING", "DONE"]) {
    run(
      "XMLHttpRequest." + key,
      base +
        done +
        states +
        opened +
        send +
        `print(X.${key},x.${key},states.indexOf(x.${key}),x.readyState===X.${key});`,
      true
    );
  }
  run(
    "XMLHttpRequest.readyState",
    base +
      done +
      states +
      opened +
      send +
      `print(states.join(','));x.open('GET',url);print(x.readyState,x.status);`,
    true
  );
  run(
    "XMLHttpRequest.open",
    base +
      `for(const method of ['TRACE','bad method','GET']){try{x.open(method,url);print(x.readyState);}catch(e){print((e as Error).name,x.readyState);}}`
  );
  run(
    "XMLHttpRequest.send",
    base +
      done +
      `try{x.send();}catch(e){print((e as Error).name);}` +
      opened +
      `x.send();try{x.send();}catch(e){print((e as Error).name);}await done;print(x.status,x.responseText.length);`,
    true
  );
  run(
    "XMLHttpRequest.abort",
    base +
      `const events:string[]=[];for(const key of ['loadstart','abort','loadend'])x.addEventListener(key,()=>events.push(key+':'+x.readyState));` +
      opened +
      `x.send();x.abort();x.abort();print(events.join(','),x.readyState,x.status);`
  );
  for (const key of ["status", "statusText", "responseURL", "responseText"]) {
    run(
      "XMLHttpRequest." + key,
      base +
        done +
        `print(x.${key});` +
        opened +
        send +
        `print(JSON.stringify(x.${key}));`,
      true
    );
  }
  run(
    "XMLHttpRequest.response",
    base +
      done +
      opened +
      `x.responseType='arraybuffer';print(x.response);` +
      send +
      `print(x.response===x.response,Array.from(new Uint8Array(x.response)).join(','));`,
    true
  );
  run(
    "XMLHttpRequest.responseType",
    base +
      done +
      `x.open('GET','data:application/json,%7B%22n%22%3A7%7D');print(x.responseType);x.responseType='json';` +
      send +
      `print(x.responseType,x.response.n);try{print(x.responseText);}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "XMLHttpRequest.responseXML",
    base +
      done +
      `x.open('GET','data:application/xml,%3Croot%3Evalue%3C%2Froot%3E');` +
      send +
      `print(x.responseXML?.documentElement.localName,x.responseXML?.documentElement.textContent);`,
    true
  );
  run(
    "XMLHttpRequest.overrideMimeType",
    base +
      done +
      `x.open('GET','data:text/plain,%3Ca%2F%3E');x.overrideMimeType('application/xml');` +
      send +
      `print(x.responseXML?.documentElement.localName);try{x.overrideMimeType('text/plain');}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "XMLHttpRequest.getAllResponseHeaders",
    base +
      done +
      `print(JSON.stringify(x.getAllResponseHeaders()));` +
      opened +
      send +
      `print(JSON.stringify(x.getAllResponseHeaders()));`,
    true
  );
  run(
    "XMLHttpRequest.getResponseHeader",
    loaded +
      `print(x.getResponseHeader('Content-Type'),x.getResponseHeader('content-type'),x.getResponseHeader('missing'));`,
    true
  );
  run(
    "XMLHttpRequest.setRequestHeader",
    base +
      `try{x.setRequestHeader('X-Tag','one');}catch(e){print((e as Error).name);}` +
      opened +
      `x.setRequestHeader('X-Tag','one');for(const pair of [['bad name','v'],['X-Test','line\\nbreak']]){try{x.setRequestHeader(pair[0],pair[1]);}catch(e){print((e as Error).name);}}`
  );
  run(
    "XMLHttpRequest.timeout",
    base +
      `print(x.timeout);x.timeout=25.5;print(x.timeout);` +
      opened +
      `x.timeout=0;print(x.timeout);`
  );
  run(
    "XMLHttpRequest.withCredentials",
    base +
      `print(x.withCredentials);x.withCredentials=true;` +
      opened +
      `print(x.withCredentials);x.send();try{x.withCredentials=false;}catch(e){print((e as Error).name);}x.abort();`
  );
  const onState = `let calls=0;const listen=(e:Event)=>{calls++;print(e.type,e.target===x,e.currentTarget===x,x.readyState);};`;
  run(
    "XMLHttpRequest.onreadystatechange",
    base +
      onState +
      `print(x.onreadystatechange===null);x.onreadystatechange=listen;` +
      opened +
      `x.onreadystatechange=null;x.abort();` +
      opened +
      `print(calls);`
  );
  run(
    "XMLHttpRequestEventMap.readystatechange",
    base +
      done +
      onState +
      `x.addEventListener('readystatechange',(e:XMLHttpRequestEventMap['readystatechange'])=>listen(e));` +
      opened +
      send +
      `print(calls);`,
    true
  );
  for (const remove of [false, true]) {
    run(
      "XMLHttpRequest." + (remove ? "remove" : "add") + "EventListener",
      base +
        onState +
        `x.addEventListener('readystatechange',listen);x.addEventListener('readystatechange',listen);` +
        (remove ? `x.removeEventListener('readystatechange',listen);` : "") +
        opened +
        `print(calls);`
    );
  }
  run(
    "XMLHttpRequest.upload",
    base +
      `const u=x.upload;` +
      opened +
      `print(u===x.upload,u!==x,u instanceof window.XMLHttpRequestUpload);`
  );
  for (const owner of ["XMLHttpRequestEventTarget", "XMLHttpRequestUpload"]) {
    const setup = base + `const C=window.${owner};const target:${owner}=x.upload;`;
    run(
      owner,
      setup +
        `print(target instanceof C,target instanceof window.EventTarget);try{Reflect.construct(C,[]);}catch(e){print((e as Error).name);}`
    );
    run(
      owner + ".prototype",
      setup +
        `print(C.prototype.isPrototypeOf(target),C.prototype.constructor===C,Object.getPrototypeOf(C.prototype)===window.${owner === "XMLHttpRequestUpload" ? "XMLHttpRequestEventTarget" : "EventTarget"}.prototype);`
    );
    for (const remove of [false, true]) {
      run(
        owner + "." + (remove ? "remove" : "add") + "EventListener",
        setup +
          `let hits=0;const listener=(e:Event)=>{hits++;print(e.target===target,e.type);};target.addEventListener('progress',listener);` +
          (remove ? `target.removeEventListener('progress',listener);` : "") +
          `target.dispatchEvent(new window.ProgressEvent('progress'));print(hits);`
      );
    }
  }
  // Exercise event-map bindings separately from handler properties. Dispatch
  // defined progress values so listener assertions do not depend on chunking.
  for (const type of [
    "abort",
    "error",
    "load",
    "loadend",
    "loadstart",
    "progress",
    "timeout"
  ]) {
    const setup =
      base +
      `const target:XMLHttpRequestEventTarget=x;let calls=0;const listener=(e:ProgressEvent)=>{calls++;print(e.type,e.target===x,e.currentTarget===x,e.loaded,e.total,e.lengthComputable);};`;
    const fire = `target.dispatchEvent(new window.ProgressEvent('${type}',{lengthComputable:true,loaded:3,total:5}));`;
    run(
      "XMLHttpRequestEventTarget.on" + type,
      setup +
        `print(target.on${type}===null);target.on${type}=listener;` +
        fire +
        `target.on${type}=null;` +
        fire +
        `print(calls);`
    );
    run(
      "XMLHttpRequestEventTargetEventMap." + type,
      setup +
        `target.addEventListener('${type}',(e:XMLHttpRequestEventTargetEventMap['${type}'])=>listener(e),{once:true});` +
        fire +
        fire +
        `print(calls);`
    );
  }
}
