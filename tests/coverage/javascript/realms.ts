import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// A blank child document gives both hosts the same address and a fresh history.
// Never navigate the outer page or print an environment-specific URL or time.
export function realms(p: Probes) {
  const { run, group } = browserProbes(p);
  const frame = `const frame=document.createElement("iframe");document.body.appendChild(frame);
    const child=frame.contentWindow!, doc=frame.contentDocument!;`;
  const location = frame + `const loc=child.location;`;
  run(
    "Location",
    `print(window.location instanceof Location,document instanceof Location);`
  );
  run(
    "Location.prototype",
    `print(Object.getPrototypeOf(window.location)===Location.prototype);`
  );
  for (const key of [
    "protocol",
    "hostname",
    "host",
    "pathname",
    "port",
    "search",
    "origin",
    "href"
  ]) {
    run(
      "Location." + key,
      location +
        `print(JSON.stringify(loc.${key}),loc.${key}===new URL(doc.URL).${key});`
    );
  }
  group("Location", location, {
    toString: `print(loc.toString(),loc.toString()===loc.href);`,
    hash: `loc.hash="point";print(loc.hash,doc.URL.endsWith("#point"));`,
    assign: `loc.assign("about:blank#next");print(loc.hash,loc.href===doc.URL);`,
    replace: `const prior=child.history.length;loc.replace("about:blank#other");print(loc.hash,loc.href===doc.URL,child.history.length-prior);`,
    ancestorOrigins: `print(loc.ancestorOrigins.length>0,loc.ancestorOrigins.item(0)!==null);`
  });
  group("DOMStringList", location + `const origins=loc.ancestorOrigins;`, {
    length: `print(origins.length>0,origins.item(origins.length));`,
    item: `print(origins.item(0)===origins[0],origins.item(999));`,
    contains: `print(origins.contains(origins[0]),origins.contains("missing"));`,
    "[Symbol.iterator]": `const it=origins[Symbol.iterator]();print(it.next().value===origins[0]);`
  });
  group("HTMLIFrameElement", frame, {
    contentDocument: `print(doc===child.document,doc===document,doc.body.tagName);`,
    contentWindow: `print(frame.contentWindow===child,child.parent===window);`,
    getSVGDocument: `print(frame.getSVGDocument()===null);`,
    loading: `print(frame.loading);frame.loading="lazy";print(frame.getAttribute("loading"),frame.loading);
      frame.setAttribute("loading","invalid");print(frame.loading);frame.setAttribute("loading","EAGER");print(frame.loading);
      frame.setAttribute("loading"," lazy");print(frame.loading);frame.removeAttribute("loading");print(frame.loading);`,
    longDesc: `frame.longDesc="about:blank#long";print(frame.longDesc,frame.getAttribute("longdesc"));`,
    referrerPolicy: `frame.referrerPolicy="no-referrer";print(frame.getAttribute("referrerpolicy"),frame.referrerPolicy);`,
    sandbox: `const tokens=frame.sandbox;tokens.add("allow-forms");print(tokens.contains("allow-forms"),frame.getAttribute("sandbox"));`,
    src: `const detached=document.createElement("iframe");detached.src="about:blank#frame";print(detached.src,detached.getAttribute("src"));`
  });
  group("Window", frame, {
    frameElement: `print(child.frameElement===frame);`,
    parent: `print(child.parent===window,child!==window);`,
    top: `print(child.top===window.top,child.top!==child);`,
    outerWidth: `print(Number.isFinite(child.outerWidth),child.outerWidth>=0);`,
    outerHeight: `print(Number.isFinite(child.outerHeight),child.outerHeight>=0);`,
    screenX: `print(Number.isFinite(child.screenX),child.screenX===child.screenLeft);`,
    screenY: `print(Number.isFinite(child.screenY),child.screenY===child.screenTop);`,
    screenLeft: `print(Number.isFinite(child.screenLeft),child.screenLeft===child.screenX);`,
    screenTop: `print(Number.isFinite(child.screenTop),child.screenTop===child.screenY);`
  });
  group("Document", frame, {
    defaultView: `print(doc.defaultView===child,doc.defaultView!==window);`,
    documentURI: `print(doc.documentURI,doc.documentURI===doc.URL);`,
    URL: `print(doc.URL,doc.URL===child.location.href);`,
    location: `print(doc.location===child.location,doc.location===document.location);`,
    currentScript: `print(doc.currentScript===null);`,
    readyState: `print(doc.readyState);`,
    scripts: `const scripts=doc.scripts;const script=doc.createElement("script");script.type="application/json";doc.body.appendChild(script);print(scripts.length,scripts[0]===script);script.remove();print(scripts.length);`,
    embeds: `const list=doc.embeds;const element=doc.createElement("embed");doc.body.appendChild(element);print(list.length,list[0]===element);`,
    plugins: `const plugin=doc.createElement("embed");doc.body.appendChild(plugin);print(doc.plugins.length,doc.plugins[0]===plugin);`,
    applets: `print(doc.applets.length,doc.applets.item(0));`,
    designMode: `print(doc.designMode);doc.designMode="on";print(doc.designMode);doc.designMode="off";print(doc.designMode);`,
    hidden: `print(doc.hidden,doc.hidden===document.hidden);`,
    visibilityState: `print(doc.visibilityState,doc.visibilityState===document.visibilityState);`,
    compatMode: `print(doc.compatMode===document.compatMode,doc.doctype===null);`,
    scrollingElement: `const expected=doc.compatMode==="BackCompat" ? doc.body : doc.documentElement;print(doc.scrollingElement===expected,doc.scrollingElement!==null);`
  });
  const history = frame + `const h=child.history;`;
  group("History", history, {
    length: `const before=h.length;h.pushState(1,"");print(h.length-before);h.replaceState(2,"");print(h.length-before);h.pushState(3,"");print(h.length-before);`,
    state: `print(h.state);h.replaceState({a:[3,4]},"");print(h.state.a.join(","));`,
    pushState: `const value={x:3};h.pushState(value,"");value.x=7;print(h.state.x,h.state!==value);`,
    replaceState: `const value={x:2};h.replaceState(value,"");print(h.state.x,h.state!==value);`,
    scrollRestoration: `print(h.scrollRestoration);h.scrollRestoration="manual";print(h.scrollRestoration);`
  });
  group("WindowOrWorkerGlobalScope", "", {
    atob: `print(window.atob("YWJj"),window.atob("AP8=").charCodeAt(1));`,
    btoa: `print(window.btoa("abc"),window.btoa(String.fromCharCode(0,255)));`,
    structuredClone: `const value={items:[2]};const copied=window.structuredClone(value);value.items[0]=3;print(copied.items[0],value!==copied,copied.items!==value.items);`,
    crossOriginIsolated: `print(window.crossOriginIsolated,window.crossOriginIsolated===globalThis.crossOriginIsolated);`
  });
  run(
    "WindowOrWorkerGlobalScope.queueMicrotask",
    `const order=[1];await new Promise<void>(resolve=>{window.queueMicrotask(()=>{order.push(3);resolve();});order.push(2);});print(order.join(","));`,
    true
  );
  run(
    "WindowOrWorkerGlobalScope.setTimeout",
    `const result=await new Promise<string>(resolve=>window.setTimeout(resolve,0,"timer"));print(result);`,
    true
  );
  run(
    "WindowOrWorkerGlobalScope.setInterval",
    `let n=0;await new Promise<void>(resolve=>{const id=window.setInterval(()=>{if(++n===2){window.clearInterval(id);resolve();}},1);});print(n);`,
    true
  );
  for (const kind of ["Timeout", "Interval"]) {
    run(
      "WindowOrWorkerGlobalScope.clear" + kind,
      `let n=0;const id=window.set${kind}(()=>n++,0);window.clear${kind}(id);await new Promise<void>(resolve=>window.setTimeout(resolve,2));print(n);`,
      true
    );
  }
  run(
    "URL.createObjectURL",
    `const b=new Blob(["one"]);const x=URL.createObjectURL(b),y=URL.createObjectURL(b);print(x.startsWith("blob:"),x!==y);URL.revokeObjectURL(x);URL.revokeObjectURL(y);`
  );
  run(
    "URL.revokeObjectURL",
    `const url=URL.createObjectURL(new Blob(["example"]));URL.revokeObjectURL(url);try{await fetch(url);print("read");}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "WindowOrWorkerGlobalScope.fetch",
    `const url=URL.createObjectURL(new Blob(["local"],{type:"text/plain"}));const res=await window.fetch(url);URL.revokeObjectURL(url);print(res.status,res.headers.get("content-type"),res.headers.get("content-length"),await res.text());`,
    true
  );
  run("CSS.escape", `print(CSS.escape("a b"),CSS.escape("#name"));`);
  run(
    "CSS.supports",
    `print(CSS.supports("display","block"),CSS.supports("color","not-a-color"));`
  );
}

export function frameState(p: Probes) {
  const { run, group } = browserProbes(p);
  run(
    "navigation",
    `const nav=navigation;print(nav===window.navigation,nav===navigation,nav!==(window.history as unknown));`
  );
  run(
    "Window.navigation",
    `const frame=document.createElement('iframe');document.body.appendChild(frame);
    const child=frame.contentWindow!;print(child.navigation===child.navigation,child.navigation!==window.navigation);`
  );
  group("Navigation", `const nav=window.navigation;`, {
    canGoBack: `print(nav.canGoBack);history.replaceState({page:1},'');print(nav.canGoBack);`,
    canGoForward: `print(nav.canGoForward);history.replaceState({page:1},'');print(nav.canGoForward);`
  });
  // A sandbox without allow-same-origin cannot expose either storage area.
  const sandbox = `const frame=document.createElement('iframe');frame.setAttribute('sandbox','');
    document.body.appendChild(frame);const child=frame.contentWindow!;`;
  for (const key of ["localStorage", "sessionStorage"]) {
    run(
      key === "localStorage"
        ? "WindowLocalStorage.localStorage"
        : "WindowSessionStorage.sessionStorage",
      sandbox + `try{print(child.${key}.length);}catch(e){print((e as Error).name);}`
    );
  }
  run(
    "StorageEventInit.storageArea",
    `const e=new StorageEvent('storage',{storageArea:null});print(e.storageArea);
    for(const storageArea of [{},42,'localStorage',Object.create(null)]){
      try{Reflect.construct(StorageEvent,['storage',{storageArea}]);print('accepted');}catch(error){print((error as Error).name);}
    }
    try{Reflect.apply(e.initStorageEvent,e,['changed',false,false,null,null,null,'',{}]);}catch(error){print((error as Error).name,e.type,e.storageArea);}`
  );
  run(
    "StorageEvent.storageArea",
    `const e=new StorageEvent('storage');print(e.storageArea);`
  );
}
