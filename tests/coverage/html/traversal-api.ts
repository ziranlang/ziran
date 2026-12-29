import { verify } from "./api.ts";

verify(
  ["History.back()", "History.forward()", "History.go(delta)", "event/Window.popstate"],
  `history.replaceState(1,'','#a');history.pushState(2,'','#b');history.pushState(3,'','#c');let log='';window.onpopstate=e=>{log+=e.state;if(log==='2')history.forward();else if(log==='23')history.go(-2);else print(log==='231' && location.hash==='#a');};history.back();`
);
verify(
  ["Location.assign(url)", "Location.replace(url)", "event/Window.hashchange"],
  `const n=history.length;let first=false;window.onhashchange=e=>{if(!first){first=e.newURL.endsWith('#a') && history.length===n+1;location.replace('#b');}else print(e.oldURL.endsWith('#a') && e.newURL.endsWith('#b') && history.length===n+1 && location.hash==='#b');};location.assign('#a');`
);
verify(
  [
    "Navigation.back(options)",
    "Navigation.forward(options)",
    "Navigation.traverseTo(key, options)",
    "enum-value/NavigationType.traverse",
    "NavigationDestination.index",
    "NavigationDestination.id",
    "NavigationDestination.key"
  ],
  `const a=navigation.currentEntry;history.pushState(2,'','#b');const b=navigation.currentEntry;let correct=true;navigation.onnavigate=e=>{const d=e.destination;const target=navigation.entries()[d.index];correct=correct && e.navigationType==='traverse' && d.key===target.key && d.id===target.id;};navigation.back().finished.then(x=>{navigation.forward().finished.then(y=>{navigation.traverseTo(a.key).finished.then(z=>print(correct && x===a && y===b && z===a));});});`
);
verify(
  [
    "NavigationHistoryEntry.ondispose",
    "event/NavigationHistoryEntry.dispose",
    "enum/NavigationHistoryBehavior",
    "enum-value/NavigationHistoryBehavior.replace",
    "dict-member/NavigationNavigateOptions.history",
    "enum-value/NavigationType.replace"
  ],
  `const a=navigation.currentEntry;let replace=false;navigation.onnavigate=e=>{replace=e.navigationType==='replace';};a.ondispose=e=>{const b=navigation.currentEntry;print(replace && e.type==='dispose' && b.key===a.key && b.id!==a.id && a.index===-1 && b.url.endsWith('#b'));};navigation.navigate('#b',{history:'replace'});`
);
for (const history of ["auto", "push"]) {
  verify(
    ["enum-value/NavigationHistoryBehavior." + history],
    `const a=navigation.currentEntry;navigation.navigate('#push',{history:'${history}'}).finished.then(b=>print(b.index===a.index+1 && b.key!==a.key && b.url.endsWith('#push')));`
  );
}
verify(
  [
    "dictionary/NavigationCurrentEntryChangeEventInit",
    "dict-member/NavigationCurrentEntryChangeEventInit.from",
    "dict-member/NavigationCurrentEntryChangeEventInit.navigationType"
  ],
  `const a=navigation.currentEntry;const e=new window.NavigationCurrentEntryChangeEvent('currententrychange',{from:a,navigationType:'replace'});print(e.from===a && e.navigationType==='replace');`
);
const fields = [
  "canIntercept",
  "destination",
  "downloadRequest",
  "formData",
  "hasUAVisualTransition",
  "hashChange",
  "info",
  "navigationType",
  "signal",
  "sourceElement",
  "userInitiated"
];
verify(
  [
    "dictionary/NavigateEventInit",
    ...fields.map((k) => "dict-member/NavigateEventInit." + k),
    "NavigateEvent.downloadRequest",
    "NavigateEvent.formData",
    "NavigateEvent.hasUAVisualTransition",
    "NavigateEvent.sourceElement"
  ],
  `navigation.onnavigate=e=>{const data=new FormData();const button=document.createElement('button');const init={destination:e.destination,signal:e.signal,info:17,canIntercept:true,hashChange:true,navigationType:'traverse',downloadRequest:'x.txt',formData:data,sourceElement:button,userInitiated:true,hasUAVisualTransition:true};const n=new window.NavigateEvent('navigate',init);print(${fields.map((k) => `n.${k}===init.${k}`).join(" && ")});};navigation.navigate('#test');`
);
verify(
  [
    "interface/PageSwapEvent",
    "dictionary/PageSwapEventInit",
    "dict-member/PageSwapEventInit.activation",
    "PageSwapEvent.activation",
    "NavigationActivation.from"
  ],
  `const activation=navigation.activation;const e=new window.PageSwapEvent('pageswap',{activation});print(e.activation===activation && e.activation.entry===navigation.currentEntry && e.activation.from===null);`
);
verify(
  ["Navigation.onnavigateerror", "event/Navigation.navigateerror"],
  `navigation.onnavigateerror=e=>print(e.type==='navigateerror' && e.error.message==='interrupted' && e.cancelable && e.message.includes('interrupted'));navigation.onnavigate=e=>{e.intercept({handler:()=>Promise.reject(Error('interrupted'))});};navigation.navigate('#fail').finished.catch(()=>{});`
);
verify(
  [
    "dictionary/NavigationInterceptOptions",
    "dict-member/NavigationInterceptOptions.handler",
    "dict-member/NavigationInterceptOptions.focusReset",
    "dict-member/NavigationInterceptOptions.scroll",
    "callback/NavigationInterceptHandler",
    "NavigateEvent.intercept(options)",
    "NavigateEvent.scroll()",
    "enum/NavigationFocusReset",
    "enum/NavigationScrollBehavior",
    "enum-value/NavigationFocusReset.manual",
    "enum-value/NavigationScrollBehavior.manual"
  ],
  `const b=document.createElement('button');document.body.append(b);b.focus();let called=false;navigation.onnavigate=e=>e.intercept({focusReset:'manual',scroll:'manual',handler:()=>{e.scroll();called=true;}});navigation.navigate('#manual').finished.then(()=>print(called && document.activeElement===b && location.hash==='#manual'));`
);
verify(
  [
    "interface/NavigationTransition",
    "Navigation.transition",
    "NavigationTransition.from",
    "NavigationTransition.to",
    "NavigationTransition.navigationType",
    "NavigationTransition.committed",
    "NavigationTransition.finished",
    "enum-value/NavigationFocusReset.after-transition",
    "enum-value/NavigationScrollBehavior.after-transition"
  ],
  `const a=navigation.currentEntry;const b=document.createElement('button');document.body.append(b);b.focus();navigation.onnavigate=e=>e.intercept({focusReset:'after-transition',scroll:'after-transition',handler:()=>{const t=navigation.transition;t.committed.then(()=>t.finished.then(()=>print(t.from===a && t.to===e.destination && t.navigationType==='push' && navigation.transition===null && document.activeElement!==b)));}});navigation.navigate('#next');`
);
verify(
  [
    "interface/NavigationPrecommitController",
    "NavigationPrecommitController.redirect(url, options)",
    "NavigationPrecommitController.addHandler(handler,)",
    "callback/NavigationPrecommitHandler",
    "dict-member/NavigationInterceptOptions.precommitHandler"
  ],
  `let log='';navigation.onnavigate=e=>e.intercept({precommitHandler:c=>{log+='a';c.redirect('#final',{state:12});c.addHandler(()=>{log+='b';});}});navigation.navigate('#first').finished.then(entry=>print(log==='ab' && entry.url.endsWith('#final') && entry.getState()===12));`
);
