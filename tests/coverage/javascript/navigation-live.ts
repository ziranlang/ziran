import type { secureBrowser } from "./secure-browser.ts";

// The fixture iframe is initially about:blank. Its fresh loopback parent owns
// a committed document and a session history, isolated for each program.
const page = `const w=window.parent as typeof window;const n=w.navigation;const first=n.currentEntry!;`;
const push = `w.history.pushState({value:8},'','#next');`;
const replace = `w.history.replaceState({value:9},'','#replaced');`;
const current = page + `const activation=n.activation!;`;
const change =
  page +
  `const changes:NavigationCurrentEntryChangeEvent[]=[];n.addEventListener('currententrychange',e=>changes.push(e));`;
const navigation =
  page +
  `const events:NavigateEvent[]=[];n.addEventListener('navigate',e=>events.push(e));` +
  push +
  `const e=events[0];const d=e.destination;`;

export function liveNavigation({ run, group }: ReturnType<typeof secureBrowser>) {
  group("NavigationActivation", current, {
    "": `print(activation instanceof w.NavigationActivation,activation===n.activation);${push}print(n.activation===activation);`,
    prototype: `print(Object.getPrototypeOf(activation)===w.NavigationActivation.prototype,Object.prototype.toString.call(activation));`,
    entry: `print(activation.entry===first);${push}print(activation.entry===first,activation.entry===n.currentEntry);`,
    from: `print(activation.from,Reflect.set(activation,'from',first),activation.from===null);`,
    navigationType: `print(activation.navigationType,Reflect.set(activation,'navigationType','reload'),activation.navigationType);`
  });
  group("NavigationHistoryEntry", page, {
    "": `print(first instanceof w.NavigationHistoryEntry,first instanceof w.EventTarget,first===n.entries()[0]);`,
    prototype: `const proto=Object.getPrototypeOf(first);print(proto===w.NavigationHistoryEntry.prototype,Object.getPrototypeOf(proto)===w.EventTarget.prototype,Object.prototype.toString.call(first));`,
    index: `print(first.index);${push}print(first.index,n.currentEntry!.index,n.entries().indexOf(n.currentEntry!));`,
    id: `const id=first.id;${replace}print(id.length>0,id!==n.currentEntry!.id,first.id===id);`,
    key: `const key=first.key;${replace}print(key.length>0,key===n.currentEntry!.key);${push}print(key!==n.currentEntry!.key);`,
    sameDocument: `print(first.sameDocument);${push}print(first.sameDocument,n.currentEntry!.sameDocument,Reflect.set(first,'sameDocument',false));`,
    url: `const url=first.url;print(url===w.location.href);${push}print(first.url===url,n.currentEntry!.url===w.location.href,n.currentEntry!.url!.endsWith('#next'));`,
    getState: `const value={nested:[1,2]};n.updateCurrentEntry({state:value});value.nested[0]=3;const a=first.getState() as typeof value;a.nested[1]=9;const b=first.getState() as typeof value;print(a!==b,b.nested.join());${push}print(n.currentEntry!.getState(),w.history.state.value);`,
    ondispose: `let seen=0;first.ondispose=ev=>{if(ev.target===first)seen++;};first.dispatchEvent(new w.Event('dispose'));first.ondispose=null;first.dispatchEvent(new w.Event('dispose'));print(seen);`,
    addEventListener: `let seen=0;const visit=()=>{seen++;};first.addEventListener('dispose',visit,{once:true});first.dispatchEvent(new w.Event('dispose'));first.dispatchEvent(new w.Event('dispose'));print(seen);`,
    removeEventListener: `let seen=0;const visit=()=>{seen++;};first.addEventListener('dispose',visit);first.dispatchEvent(new w.Event('dispose'));first.removeEventListener('dispose',visit);first.dispatchEvent(new w.Event('dispose'));print(seen);`
  });
  run(
    "NavigationHistoryEntryEventMap.dispose",
    page +
      `first.addEventListener('dispose',(e:NavigationHistoryEntryEventMap['dispose'])=>print(e.type,e.target===first,e.bubbles));first.dispatchEvent(new w.Event('dispose'));`
  );
  group("NavigationCurrentEntryChangeEvent", change, {
    from: `${push}const second=n.currentEntry;${replace}print(changes.length,changes[0].from===first,changes[1].from===second);`,
    navigationType: `n.updateCurrentEntry({state:1});${push}${replace}print(changes.length,changes[0].navigationType,changes[1].navigationType,changes[2].navigationType);`
  });
  run(
    "NavigationCurrentEntryChangeEventInit.navigationType",
    page +
      `for(const kind of ['push','replace','traverse'] as const){const ev=new w.NavigationCurrentEntryChangeEvent('change',{from:first,navigationType:kind});print(ev.from===first,ev.navigationType);}`
  );
  group("NavigationDestination", navigation, {
    "": `print(d instanceof w.NavigationDestination,d===e.destination);`,
    prototype: `print(Object.getPrototypeOf(d)===w.NavigationDestination.prototype,Object.prototype.toString.call(d));`,
    url: `print(d.url===w.location.href,d.url.endsWith('#next'),d.url!==first.url);`,
    index: `print(d.index,n.currentEntry!.index,Reflect.set(d,'index',7));`,
    key: `print(d.key,Reflect.set(d,'key','abc'),d.key===n.currentEntry!.key);`,
    id: `print(d.id,Reflect.set(d,'id','abc'),d.id===n.currentEntry!.id);`,
    sameDocument: `print(d.sameDocument,Reflect.set(d,'sameDocument',false),d.sameDocument);`,
    getState: `print(d.getState(),w.history.state.value);try{d.getState.call({})}catch(err){print((err as Error).name)}`
  });
  group("NavigateEvent", navigation, {
    destination: `print(e.destination===d,d.url===w.location.href,d.sameDocument);`,
    navigationType: `${replace}print(e.navigationType,events[1].navigationType);`,
    hashChange: `${replace}print(e.hashChange,events[1].hashChange,Reflect.set(e,'hashChange',true));`,
    canIntercept: `print(e.canIntercept,Reflect.set(e,'canIntercept',false),e.canIntercept);`,
    signal: `print(e.signal instanceof w.AbortSignal,e.signal.aborted,e.signal===e.signal);`,
    intercept: `try{e.intercept({handler:async()=>{print('late')}})}catch(err){print((err as Error).name)}`,
    scroll: `try{e.scroll()}catch(err){print((err as Error).name)}`
  });
  const setup = navigation + `const init={destination:d,signal:e.signal};`;
  for (const [key, value, observation] of [
    ["downloadRequest", "'notes.txt'", "v.downloadRequest"],
    ["formData", "new w.FormData()", "v.formData===value"],
    ["hasUAVisualTransition", "true", "v.hasUAVisualTransition"],
    ["info", "{count:3}", "v.info===value"],
    ["sourceElement", "w.document.createElement('a')", "v.sourceElement===value"],
    ["userInitiated", "true", "v.userInitiated"],
    ["hashChange", "true", "v.hashChange"],
    ["navigationType", "'reload' as const", "v.navigationType"]
  ]) {
    const body =
      setup +
      `const value=${value};const v=new w.NavigateEvent('navigate',{...init,${key}:value});print(e.${key},${observation},Reflect.set(v,'${key}',null));`;
    run("NavigateEventInit." + key, body);
    if (key !== "hashChange" && key !== "navigationType") {
      run(
        "NavigateEvent." + key,
        setup +
          `const value=${value};const v=new w.NavigateEvent('navigate',{...init,${key}:value});print(${observation},new w.NavigateEvent('navigate',init).${key});`
      );
    }
  }
  run(
    "NavigateEventInit.signal",
    navigation +
      `const c=new w.AbortController();const v=new w.NavigateEvent('navigate',{destination:d,signal:c.signal});print(v.signal===c.signal,v.signal.aborted);c.abort();print(v.signal.aborted,e.signal.aborted);`
  );

  const transition =
    page +
    `let release=()=>{};const gate=new Promise<void>(resolve=>{release=resolve});n.onnavigate=e=>e.intercept({handler:()=>gate});const result=n.navigate('#detail');const t=n.transition!;`;
  const finish = `release();await result.finished;print(n.transition===null);`;
  group(
    "NavigationTransition",
    transition,
    {
      "": `print(t instanceof w.NavigationTransition,t===n.transition);`,
      prototype: `print(Object.getPrototypeOf(t)===w.NavigationTransition.prototype,Object.prototype.toString.call(t));`,
      from: `print(t.from===first,t.from!==n.currentEntry,Reflect.set(t,'from',null));`,
      navigationType: `print(t.navigationType,Reflect.set(t,'navigationType','traverse'),t.navigationType);`,
      committed: `print(t.committed===t.committed,await t.committed,n.currentEntry!==first);`
    },
    finish
  );
  // The oracle runs in a child realm. Check the transition's own lifetime
  // explicitly, without racing a foreign result promise against its callbacks.
  run(
    "NavigationTransition.finished",
    transition +
      `let settled=false;const done=t.finished.then(value=>{settled=true;print(value,n.transition===null)});await t.committed;print(t.finished===t.finished,n.transition===t,settled);release();await done;print(settled,(await result.finished)===n.currentEntry);`
  );
  const prepare =
    page +
    `const seen:string[]=[];n.onnavigate=e=>e.intercept({precommitHandler:async c=>{`;
  const commit = `}});const result=n.navigate('#start');const entry=await result.finished;print(seen.join(','),entry===n.currentEntry);`;
  group(
    "NavigationPrecommitController",
    prepare,
    {
      "": `print(c instanceof window.NavigationPrecommitController,n.currentEntry===first);try{Reflect.construct(window.NavigationPrecommitController,[])}catch(e){print((e as Error).name)}`,
      prototype: `print(Object.getPrototypeOf(c)===window.NavigationPrecommitController.prototype,Object.prototype.toString.call(c),typeof window.NavigationPrecommitController.prototype.redirect);`,
      addHandler: `c.addHandler(()=>{seen.push(n.currentEntry===first?'early':'committed')});seen.push('prepare');`,
      redirect: `c.redirect('#redirected',{state:{page:9}});`
    },
    commit +
      `print(entry!.url!.endsWith('#redirected'),JSON.stringify(entry!.getState()));`
  );
  for (const key of ["handler", "precommitHandler"]) {
    run(
      "NavigationInterceptOptions." + key,
      page +
        `const seen:string[]=[];n.onnavigate=e=>{e.intercept({${key}:async()=>{seen.push(n.currentEntry===first?'before':'after')}});seen.push('dispatch')};await n.navigate('#detail').finished;print(seen.join(),first!==n.currentEntry);`
    );
  }
  for (const key of ["focusReset", "scroll"]) {
    run(
      "NavigationInterceptOptions." + key,
      page +
        `let reads=0;n.onnavigate=e=>{try{e.intercept({get ${key}(){reads++;return 'invalid' as 'manual'}})}catch(error){print((error as Error).name)}e.intercept({get ${key}(){reads++;return 'manual' as const}})};await n.navigate('#detail').finished;print(reads,first!==n.currentEntry);`
    );
  }
}
