import { verify } from "./api.ts";

function host(ids: string[], body: string) {
  verify(ids, "const n=window.navigator;" + body);
}

host(
  [
    "interface/Navigator",
    "Window.navigator",
    "Window.clientInformation",
    "interface/NavigatorID",
    "NavigatorID.appName",
    "NavigatorID.appCodeName",
    "NavigatorID.product"
  ],
  `print(window.clientInformation===n && n.appName==='Netscape' && n.appCodeName==='Mozilla' && n.product==='Gecko');`
);
host(
  ["NavigatorID.appVersion", "NavigatorID.userAgent", "NavigatorID.platform"],
  `print(n.platform.length>0 && n.userAgent.length>0 && n.appVersion===(n.userAgent.startsWith('Mozilla/')?n.userAgent.slice(8):''));`
);
host(
  ["NavigatorID.productSub", "NavigatorID.vendorSub", "NavigatorID.vendor"],
  `print(['20030107','20100101'].includes(n.productSub) && n.vendorSub==='' && ['','Google Inc.','Apple Computer, Inc.'].includes(n.vendor));`
);
host(
  [
    "interface/NavigatorLanguage",
    "NavigatorLanguage.language",
    "NavigatorLanguage.languages"
  ],
  `print(n.language.length>0 && n.language===n.languages[0] && Object.isFrozen(n.languages));`
);
host(
  [
    "interface/NavigatorConcurrentHardware",
    "NavigatorConcurrentHardware.navigator.hardwareConcurrency"
  ],
  `print(Number.isInteger(n.hardwareConcurrency) && n.hardwareConcurrency>=1);`
);
host(
  [
    "interface/UserActivation",
    "Navigator.userActivation",
    "UserActivation.isActive",
    "UserActivation.hasBeenActive"
  ],
  `const a=n.userActivation;const b=document.createElement('button');document.body.append(b);b.click();print(a===n.userActivation && !a.isActive && !a.hasBeenActive);`
);
host(
  [
    "interface/NavigatorPlugins",
    "NavigatorPlugins.pdfViewerEnabled",
    "NavigatorPlugins.javaEnabled()",
    "NavigatorPlugins.plugins",
    "NavigatorPlugins.mimeTypes",
    "PluginArray.length",
    "MimeTypeArray.length"
  ],
  `print(!n.javaEnabled() && n.plugins.length===(n.pdfViewerEnabled?5:0) && n.mimeTypes.length===(n.pdfViewerEnabled?2:0));`
);
host(
  [
    "interface/PluginArray",
    "PluginArray.item(index)",
    "PluginArray.namedItem(name)",
    "PluginArray.refresh()"
  ],
  `const p=n.plugins;const count=p.length;p.refresh();print(p===n.plugins && p.length===count && p.item(count)===null && p.namedItem('missing-plugin')===null);`
);
host(
  [
    "interface/MimeTypeArray",
    "MimeTypeArray.item(index)",
    "MimeTypeArray.namedItem(name)"
  ],
  `const a=n.mimeTypes;print(a===n.mimeTypes && a.item(a.length)===null && a.namedItem('application/x-none')===null);`
);
for (const method of ["registerProtocolHandler", "unregisterProtocolHandler"]) {
  host(
    [
      ...(method === "registerProtocolHandler"
        ? ["interface/NavigatorContentUtils"]
        : []),
      `NavigatorContentUtils.${method}(scheme, url)`
    ],
    `let name='';try{n.${method}('http','https://waozi.xyz/?%s');}catch(e){if(e && typeof e==='object' && 'name'in e)name=String(e.name);}print(name==='SecurityError');`
  );
}
verify(
  ["Window.closed", "Window.opener"],
  `const frame=document.createElement('iframe');document.body.append(frame);const w=frame.contentWindow;const open=!w.closed && w.opener===null;frame.remove();print(open && w.closed);`
);
verify(
  [
    "interface/BarProp",
    "BarProp.visible",
    ...[
      "locationbar",
      "menubar",
      "personalbar",
      "scrollbars",
      "statusbar",
      "toolbar"
    ].map((b) => "Window." + b)
  ],
  `print(window.locationbar.visible && window.menubar.visible && window.personalbar.visible && window.scrollbars.visible && window.statusbar.visible && window.toolbar.visible && window.toolbar!==window.menubar);`
);
verify(
  [
    "Window.external",
    "interface/External",
    "External.AddSearchProvider()",
    "External.IsSearchProviderInstalled()"
  ],
  `const e=window.external;print(e===window.external && e.AddSearchProvider()===undefined && e.IsSearchProviderInstalled()===undefined);`
);
verify(
  [
    "interface/History",
    "Window.history",
    "History.length",
    "History.state",
    "History.pushState(data, unused, url)",
    "History.replaceState(data, unused, url)"
  ],
  `const h=window.history;const n=h.length;const obj={x:2};h.pushState(obj,'','#one');obj.x=3;const added=h.length===n+1 && h.state.x===2 && location.hash==='#one';h.replaceState({x:4},'','#two');print(added && h.length===n+1 && h.state.x===4 && location.hash==='#two');`
);
verify(
  [
    "History.scrollRestoration",
    "enum/ScrollRestoration",
    "enum-value/ScrollRestoration.manual",
    "enum-value/ScrollRestoration.auto"
  ],
  `history.scrollRestoration='manual';history.pushState(2,'','#new');const m=history.scrollRestoration;history.scrollRestoration='auto';print(m==='manual' && history.scrollRestoration==='auto');`
);
verify(
  [
    "interface/Location",
    "Location.hash",
    "Location.href",
    "Location.host",
    "Location.hostname",
    "Location.port",
    "Location.search",
    "Location.protocol",
    "Location.pathname",
    "Location.origin"
  ],
  `history.replaceState(null,'','#part');const l=window.location;const u=new URL(document.URL);print(l.hash==='#part' && l.href===u.href && l.protocol===u.protocol && l.host===u.host && l.hostname===u.hostname && l.port===u.port && l.origin===u.origin && l.search===u.search && l.pathname===u.pathname);`
);
verify(
  [
    "Location.ancestorOrigins",
    "interface/DOMStringList",
    "DOMStringList.length",
    "DOMStringList.contains(string)",
    "DOMStringList.item(index)"
  ],
  `const frame=document.createElement('iframe');document.body.append(frame);const a=frame.contentWindow.location.ancestorOrigins;print(a.length===location.ancestorOrigins.length+1 && a.contains(window.origin) && a.item(0)===window.origin && a.item(a.length)===null);`
);
verify(
  ["Window.captureEvents()", "Window.releaseEvents()"],
  `let called=0;window.addEventListener('click',()=>called++);const a=window.captureEvents();document.body.click();const b=window.releaseEvents();document.body.click();print(a===undefined && b===undefined && called===2);`
);
verify(
  [
    "typedef/TimerHandler",
    "WindowOrWorkerGlobalScope.setInterval(handler, timeout, ...arguments)",
    "WindowOrWorkerGlobalScope.clearInterval(id)",
    "WindowOrWorkerGlobalScope.setTimeout(handler, timeout, ...arguments)",
    "WindowOrWorkerGlobalScope.clearTimeout(id)",
    "WindowOrWorkerGlobalScope.queueMicrotask(callback)"
  ],
  `let s='';const id=setTimeout(()=>s+='x',0);clearTimeout(id);const loop=setInterval(v=>{s+=v;clearInterval(loop);setTimeout(end=>print(s+end==='abc'),5,'c');},1,'b');queueMicrotask(()=>s+='a');`
);
verify(
  [
    "callback/FrameRequestCallback",
    "interface/AnimationFrameProvider",
    "AnimationFrameProvider.requestAnimationFrame(callback)",
    "AnimationFrameProvider.cancelAnimationFrame(handle)"
  ],
  `let ran=false;const id=requestAnimationFrame(()=>ran=true);cancelAnimationFrame(id);requestAnimationFrame(t=>print(!ran && Number.isFinite(t) && t>=0));`
);
verify(
  [
    "dictionary/StructuredSerializeOptions",
    "dict-member/StructuredSerializeOptions.transfer",
    "WindowOrWorkerGlobalScope.structuredClone(value, options)"
  ],
  `const a=new ArrayBuffer(8);new Uint8Array(a)[0]=17;const b=structuredClone({a:a,b:a},{transfer:[a]});print(a.byteLength===0 && b.a===b.b && new Uint8Array(b.a)[0]===17);`
);
verify(
  [
    "interface/Navigation",
    "Window.navigation",
    "Navigation.currentEntry",
    "Navigation.entries()",
    "Navigation.canGoBack",
    "Navigation.canGoForward",
    "interface/NavigationHistoryEntry",
    "NavigationHistoryEntry.id",
    "NavigationHistoryEntry.key",
    "NavigationHistoryEntry.index",
    "NavigationHistoryEntry.sameDocument",
    "NavigationHistoryEntry.url"
  ],
  `const nav=window.navigation;const start=nav.currentEntry;history.pushState(1,'','#second');const e=nav.currentEntry;print(nav.canGoBack && !nav.canGoForward && e.sameDocument && e.index===start.index+1 && nav.entries()[e.index]===e && e.url===location.href && e.key!==start.key && e.id!==start.id);`
);
verify(
  [
    "dictionary/NavigationUpdateCurrentEntryOptions",
    "dict-member/NavigationUpdateCurrentEntryOptions.state",
    "Navigation.updateCurrentEntry(options)",
    "NavigationHistoryEntry.getState()",
    "Navigation.oncurrententrychange",
    "event/Navigation.currententrychange",
    "interface/NavigationCurrentEntryChangeEvent",
    "NavigationCurrentEntryChangeEvent.from",
    "NavigationCurrentEntryChangeEvent.navigationType"
  ],
  `const entry=navigation.currentEntry;let changed=false;navigation.oncurrententrychange=e=>{changed=e.from===entry && e.navigationType===null && e.type==='currententrychange';};const v={x:3};navigation.updateCurrentEntry({state:v});v.x=5;print(changed && entry.getState().x===3 && entry.getState()!==entry.getState());`
);
verify(
  [
    "interface/NavigationActivation",
    "Navigation.activation",
    "NavigationActivation.entry",
    "NavigationActivation.navigationType"
  ],
  `const a=navigation.activation;print(a.entry===navigation.currentEntry && a.navigationType==='push');`
);
verify(
  [
    "interface/NavigateEvent",
    "Navigation.onnavigate",
    "event/Navigation.navigate",
    "NavigateEvent.canIntercept",
    "NavigateEvent.hashChange",
    "NavigateEvent.destination",
    "NavigateEvent.navigationType",
    "NavigateEvent.userInitiated",
    "NavigateEvent.signal",
    "NavigateEvent.info",
    "interface/NavigationDestination",
    "NavigationDestination.url",
    "NavigationDestination.sameDocument",
    "NavigationDestination.getState()",
    "dictionary/NavigationNavigateOptions",
    "dict-member/NavigationNavigateOptions.state",
    "dictionary/NavigationOptions",
    "dict-member/NavigationOptions.info",
    "enum/NavigationType",
    "enum-value/NavigationType.push",
    "Navigation.navigate(url, options)"
  ],
  `const info={id:9};navigation.onnavigate=e=>{const d=e.destination;print(e.type==='navigate' && e.canIntercept && e.hashChange && !e.userInitiated && e.navigationType==='push' && e.info===info && !e.signal.aborted && d.sameDocument && d.url.endsWith('#next') && d.getState().x===7);};navigation.navigate('#next',{state:{x:7},info});`
);
verify(
  [
    "dictionary/NavigationResult",
    "dict-member/NavigationResult.committed",
    "dict-member/NavigationResult.finished",
    "Navigation.onnavigatesuccess",
    "event/Navigation.navigatesuccess"
  ],
  `let success=false;navigation.onnavigatesuccess=e=>{success=e.type==='navigatesuccess';};const result=navigation.navigate('#finish');result.committed.then(a=>result.finished.then(b=>print(success && a===b && b===navigation.currentEntry)));`
);
verify(
  [
    "interface/MessagePort",
    "interface/MessageEventTarget",
    "MessageEventTarget.onmessage",
    "MessagePort.postMessage(message, transfer)",
    "event/Window,EventSource,MessagePort,BroadcastChannel,DedicatedWorkerGlobalScope,Worker,ServiceWorkerContainer.message"
  ],
  `const c=new MessageChannel();const b=new ArrayBuffer(8);new Uint8Array(b)[1]=31;let duplicate=false;
  try{c.port2.postMessage(b,[b,b]);}catch(e){if(e && typeof e==='object' && 'name'in e)duplicate=e.name==='DataCloneError' && b.byteLength===8;}
  c.port1.onmessage=e=>{print(duplicate && e.type==='message' && e.ports.length===0 && e.data.byteLength===8 && new Uint8Array(e.data)[1]===31 && b.byteLength===0);};c.port2.postMessage(b,[b]);`
);
verify(
  [
    "MessagePort.start()",
    "MessagePort.close()",
    "MessagePort.postMessage(message, options)"
  ],
  `const c=new MessageChannel();let started=false;const b=new ArrayBuffer(4);
  c.port1.addEventListener('message',e=>{c.port1.close();c.port2.postMessage(new ArrayBuffer(8));print(started && b.byteLength===0 && e.data.byteLength===4);});
  c.port2.postMessage(b,{transfer:[b]});setTimeout(()=>{started=true;c.port1.start();},0);`
);
verify(
  [
    "interface/BroadcastChannel",
    "BroadcastChannel.name",
    "BroadcastChannel.onmessage",
    "BroadcastChannel.postMessage(message)",
    "BroadcastChannel.close()"
  ],
  `const a=new BroadcastChannel('html-test');const b=new BroadcastChannel('html-test');const value={n:4};b.onmessage=e=>{b.close();let closed=false;try{b.postMessage('after');}catch{closed=true;}print(closed && b.name==='html-test' && e.data.n===4 && e.data!==value);a.close();};a.postMessage(value);value.n=9;`
);
verify(
  ["Window.postMessage(message, targetOrigin, transfer)"],
  `const b=new ArrayBuffer(6);window.onmessage=e=>{print(e.source===window && b.byteLength===0 && e.data.byteLength===6);};window.postMessage(b,'*',[b]);`
);
verify(
  [
    "Window.postMessage(message, options)",
    "dictionary/WindowPostMessageOptions",
    "dict-member/WindowPostMessageOptions.targetOrigin"
  ],
  `window.onmessage=e=>print(e.data==='accepted');window.postMessage('ignored',{targetOrigin:'https://waozi.xyz'});window.postMessage('accepted',{targetOrigin:'*'});`
);
verify(
  ["Window.open(url, target, features)"],
  `window.onmessage=e=>print(e.data===false);window.open('http://127.0.0.1:0/bars','_blank','popup=yes');`
);

verify(
  ["event/Window.storage"],
  `const a=document.createElement('iframe');document.body.append(a);const w=a.contentWindow;let fired=false;let sync=true;let log='';window.onstorage=e=>{fired=true;};w.onstorage=e=>{if(sync || e.storageArea!==w.localStorage || e.key!=='change' || e.url!==location.href){print(false);return;}log+=String(e.oldValue)+'/'+String(e.newValue)+';';if(e.newValue===null)print(!fired && log==='null/here;here/next;next/null;' && w.localStorage.getItem('change')===null);};localStorage.setItem('change','here');localStorage.setItem('change','here');localStorage.setItem('change','next');localStorage.removeItem('change');sync=false;`
);
