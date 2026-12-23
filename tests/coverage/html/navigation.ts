import { api } from "./api.ts";

const nav = api("nav-history-apis");
const frame = `const frame=document.createElement('iframe');frame.name='child';document.body.append(frame);const child=frame.contentWindow;if(!child)throw Error('no frame window');`;
const isolated = `const frame=document.createElement('iframe');frame.sandbox='allow-scripts';frame.srcdoc='<p>isolated';frame.onload=()=>{const child=frame.contentWindow;if(!child)throw Error('no frame window');`;

function cross(anchors: string, code: string, expected: string | boolean) {
  nav.script(anchors, isolated + code + "};document.body.append(frame);", expected);
}

cross(
  "cross-origin-objects isplatformobjectsameorigin-(-o-) shared-abstract-operations",
  "try{print(child.document.title);}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "SecurityError"
);
cross(
  "crossoriginget-(-o,-p,-receiver-) crossoriginproperties-(-o-)",
  "print(child.parent===window);",
  true
);
cross("crossoriginpropertyfallback-(-p-)", "print(child.then===undefined);", true);
cross(
  "crossoriginownpropertykeys-(-o-)",
  "print(Reflect.ownKeys(child).includes('postMessage') && !Reflect.ownKeys(child).includes('document'));",
  true
);
cross(
  "crossoriginset-(-o,-p,-v,-receiver-)",
  "try{child.name='test';print('changed');}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "SecurityError"
);
cross(
  "crossorigingetownpropertyhelper-(-o,-p-) shared-internal-slot:-crossoriginpropertydescriptormap",
  "const a=Object.getOwnPropertyDescriptor(child,'closed');const b=Object.getOwnPropertyDescriptor(child,'closed');print(a.get===b.get && a.get.call(child)===false);",
  true
);
for (const [prefix, target, key] of [
  ["location", "location", "href"],
  ["windowproxy", "window", "document"]
]) {
  const setup = `const obj=${target};`;
  for (const [operation, expression, expected] of [
    ["get", `Reflect.get(obj,'${key}')===${target}.${key}`, true],
    [
      "getownproperty",
      `Reflect.getOwnPropertyDescriptor(obj,'${key}')!==undefined`,
      true
    ],
    ["ownpropertykeys", `Reflect.ownKeys(obj).includes('${key}')`, true],
    [
      "getprototypeof",
      `Reflect.getPrototypeOf(obj)===${target === "window" ? "Window" : "Location"}.prototype`,
      true
    ],
    ["setprototypeof", "Reflect.setPrototypeOf(obj,null)", false],
    ["isextensible", "Reflect.isExtensible(obj)", true],
    ["preventextensions", "Reflect.preventExtensions(obj)", false],
    [
      "defineownproperty",
      "Reflect.defineProperty(obj,'coverageKey',{value:4,configurable:true}) && obj.coverageKey===4",
      true
    ],
    [
      "delete",
      "Reflect.deleteProperty(obj,'coverageKey') && !('coverageKey' in obj)",
      true
    ],
    ["set", "Reflect.set(obj,'coverageKey',8) && obj.coverageKey===8", true]
  ] as const) {
    nav.check(
      `${prefix}-${operation}`,
      expression,
      expected,
      setup + (operation === "delete" ? "obj.coverageKey=7;" : "")
    );
  }
}
nav.check(
  "the-window-object the-windowproxy-exotic-object integration-with-idl",
  "window.window===self && self===globalThis",
  true
);
nav.check(
  "the-location-interface",
  "location.origin===new URL(location.href).origin",
  true
);
nav.check("browser-interface-elements", "typeof window.locationbar.visible", "boolean");
nav.element(
  "named-access-on-the-window-object",
  "<div id=coverageName></div>",
  "window.coverageName===el",
  true
);
nav.check(
  "accessing-other-browsing-contexts navigating-nested-browsing-contexts-in-the-dom",
  "window.frames.child===child && child.parent===window",
  true,
  frame
);
nav.check(
  "apis-for-creating-and-navigating-browsing-contexts-by-name",
  "window.open('','child')===child",
  true,
  frame
);
nav.check(
  "script-settings-for-window-objects",
  "child.document.defaultView===child",
  true,
  frame
);
nav.check(
  "the-history-interface the-history-entry-list nav-traversal-apis",
  "history.length===before+1 && history.state.n===2",
  true,
  "const before=history.length;history.pushState({n:2},'','#two');"
);
nav.check(
  "navigation-api navigation-api-intro navigation-interface navigation-api-core",
  "navigation.entries().includes(navigation.currentEntry)",
  true
);
nav.check(
  "the-navigationhistoryentry-interface navigation-api-entry-updates",
  "navigation.currentEntry.getState().x",
  7,
  "navigation.updateCurrentEntry({state:{x:7}});"
);
nav.check(
  "navigation-activation-interface",
  "navigation.activation.entry===navigation.currentEntry",
  true
);
nav.script(
  "the-navigate-event the-navigateevent-interface navigate-event-firing the-navigationdestination-interface",
  "navigation.onnavigate=e=>print(e.destination.url.endsWith('#go') && e.hashChange);navigation.navigate('#go');",
  true
);
nav.script(
  "navigation-api-initiating-navigations ongoing-navigation-tracking",
  "navigation.navigate('#next').finished.then(entry=>print(entry===navigation.currentEntry));",
  true
);
nav.script(
  "the-navigationcurrententrychangeevent-interface",
  "const old=navigation.currentEntry;navigation.oncurrententrychange=e=>print(e.from===old);navigation.navigate('#new');",
  true
);
nav.script(
  "navigate-event-scroll-focus",
  "navigation.onnavigate=e=>e.intercept({scroll:'manual',focusReset:'manual',handler:()=>{e.scroll();print(location.hash);}});navigation.navigate('#manual');",
  "#manual"
);
nav.script(
  "the-navigationprecommitcontroller-interface",
  "navigation.onnavigate=e=>e.intercept({precommitHandler:c=>{c.redirect('#b');}});navigation.navigate('#a').finished.then(()=>print(location.hash));",
  "#b"
);
nav.check(
  "the-notrestoredreasons-interface",
  "performance.getEntriesByType('navigation')[0].notRestoredReasons===null",
  true
);
nav.check(
  "the-beforeunloadevent-interface",
  "document.createEvent('BeforeUnloadEvent').returnValue",
  ""
);
nav.check(
  "the-hashchangeevent-interface nav-traversal-event-interfaces",
  "new HashChangeEvent('hashchange',{oldURL:'a',newURL:'b'}).newURL",
  "b"
);
nav.check(
  "the-popstateevent-interface",
  "new PopStateEvent('popstate',{state:23}).state",
  23
);
nav.check(
  "the-pagetransitionevent-interface",
  "new PageTransitionEvent('pageshow',{persisted:true}).persisted",
  true
);
nav.check(
  "the-pagerevealevent-interface",
  "new PageRevealEvent('pagereveal').viewTransition===null",
  true
);
nav.check(
  "the-pageswapevent-interface",
  "new PageSwapEvent('pageswap').activation===null",
  true
);
const browsing = api("browsing-the-web");
browsing.check(
  "navigation-and-session-history session-history-entries session-history-infrastructure",
  "history.state.x",
  2,
  "history.pushState({x:2},'','#two');"
);
browsing.check(
  "low-level-operations-on-session-history centralized-modifications-of-session-history updating-the-traversable",
  "history.length===before && location.hash==='#replace'",
  true,
  "const before=history.length;history.replaceState(1,'','#replace');"
);
browsing.check(
  "document-state navigation-supporting-concepts",
  "document===before && document.URL.endsWith('#state')",
  true,
  "const before=document;history.pushState(1,'','#state');"
);
browsing.script(
  "reloading-and-traversing applying-the-history-step",
  "history.replaceState(1,'','#a');history.pushState(2,'','#b');window.onpopstate=e=>print(e.state);history.back();",
  1
);
browsing.check(
  "persisted-user-state-restoration",
  "history.scrollRestoration",
  "manual",
  "history.scrollRestoration='manual';"
);
browsing.script(
  "beginning-navigation preventing-navigation",
  "navigation.onnavigate=e=>e.preventDefault();navigation.navigate('#prevented').finished.catch(e=>print(e.name));",
  "AbortError"
);
browsing.script(
  "aborting-navigation",
  "navigation.onnavigate=e=>{if(e.destination.url.endsWith('#a'))e.intercept({handler:()=>new Promise(()=>{})});};navigation.navigate('#a').finished.catch(e=>print(e.name));navigation.navigate('#b');",
  "AbortError"
);
browsing.script(
  "scroll-to-fragid scrolling-to-a-fragment",
  `document.body.innerHTML='<div style="height:200vh"></div><div id=bottom>Here</div>';window.onhashchange=()=>print(scrollY>0);location.hash='bottom';`,
  true
);
browsing.script(
  "the-javascript:-url-special-case non-fetch-schemes-and-external-software",
  frame +
    `child.location.href='javascript:parent.postMessage(6,"*")';window.onmessage=e=>print(e.data);`,
  6
);
browsing.script(
  "navigating-across-documents updating-the-document ending-navigation",
  frame +
    `const previous=child.document;frame.onload=()=>print(child.document!==previous && child.document.title==='New');frame.srcdoc='<title>New</title>';`,
  true
);
browsing.script(
  "populating-a-session-history-entry the-usual-cross-document-navigation-case navigate-non-frag-sync",
  frame +
    `frame.onload=()=>print(child.location.href==='about:srcdoc');frame.srcdoc='<p>new';`,
  true
);
browsing.script(
  "revealing-the-document",
  frame +
    `window.onmessage=e=>print(e.data);frame.srcdoc='<script>onpageshow=()=>parent.postMessage(document.readyState,"*")</script>';`,
  "complete"
);
const sequences = api("document-sequences");
sequences.check(
  "infrastructure-for-sequences-of-documents navigables child-navigables",
  "child.frameElement===frame",
  true,
  frame
);
sequences.check(
  "creating-browsing-contexts windows",
  "child!==window && child.document.URL==='about:blank'",
  true,
  frame
);
sequences.check(
  "related-navigable-collections groupings-of-browsing-contexts nested-browsing-contexts",
  "window.frames[0]===child && child.top===window",
  true,
  frame
);
sequences.check(
  "traversable-navigables top-level-traversables",
  "window.top===window && window.parent===window",
  true
);
sequences.check("navigable-target-names", "window.open('','_self')===window", true);
sequences.check(
  "fully-active-documents garbage-collection-and-browsing-contexts",
  "child.closed",
  true,
  frame + "frame.remove();"
);
const life = api("document-lifecycle");
life.check(
  "read-ua-inline shared-document-creation-infrastructure",
  "child.document.contentType+':'+child.document.URL",
  "text/html:about:blank",
  frame
);
life.script(
  "document-lifecycle loading-documents read-html",
  frame +
    `frame.onload=()=>print(child.document.body.innerHTML);frame.srcdoc='<p>A<p>B';`,
  "<p>A</p><p>B</p>"
);
life.check(
  "read-xml",
  "new DOMParser().parseFromString('<A/>','application/xml').documentElement.localName",
  "A"
);
life.check(
  "aborting-a-document-load",
  "child.document.readyState",
  "complete",
  frame + "child.document.open();child.stop();"
);
life.check(
  "destroying-documents unloading-documents",
  "hidden",
  true,
  frame + "let hidden=false;child.onpagehide=()=>hidden=true;frame.remove();"
);
const contexts = api("browsers");
contexts.check(
  "browsers origin the-origin-interface loading-web-pages-supporting-concepts",
  "child.origin===window.origin",
  true,
  frame
);
contexts.check(
  "origin-keyed-agent-clusters",
  "typeof window.originAgentCluster",
  "boolean"
);
contexts.check(
  "sites",
  "new URL('https://a.example.org:443').origin===new URL('https://a.example.org').origin",
  true
);
contexts.script(
  "sandboxing relaxing-the-same-origin-restriction policy-containers",
  isolated +
    "try{print(child.document.domain);}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}};document.body.append(frame);",
  "SecurityError"
);
const links = api("links");
links.script(
  "following-hyperlinks",
  "const a=document.createElement('a');a.href='#linked';window.onhashchange=()=>print(location.hash);a.click();",
  "#linked"
);
const resources = api("webappapis");
resources.check("windoworworkerglobalscope-mixin atob", "atob(btoa('Hello'))", "Hello");
resources.check(
  "webappapis scripting realms-settings-objects-global-objects environments",
  "window.self===globalThis && window.document.defaultView===window",
  true
);
resources.check(
  "realms-and-their-counterparts relevant",
  "child.Array!==Array && new child.Array() instanceof child.Array",
  true,
  frame
);
resources.check(
  "current entry incumbent environment-settings-objects",
  "child.eval('globalThis')===child && child.document.baseURI===document.baseURI",
  true,
  frame
);
resources.check(
  "agents-and-agent-clusters integration-with-the-javascript-agent-cluster-formalism integration-with-the-javascript-agent-formalism",
  "child.crossOriginIsolated===window.crossOriginIsolated",
  true,
  frame
);
resources.check(
  "secure-contexts",
  "typeof isSecureContext",
  "boolean",
  "document.title='page';"
);
resources.check(
  "events event-firing idl-definitions",
  "target.dispatchEvent(new Event('go',{cancelable:true}))",
  false,
  "const target=new EventTarget();target.addEventListener('go',e=>e.preventDefault());"
);
resources.script(
  "event-loops event-loop-processing-model event-loop-for-spec-authors queuing-tasks",
  "let order='';setTimeout(()=>print(order+'T'),0);queueMicrotask(()=>order+='M');order+='S';",
  "SMT"
);
resources.script(
  "hostenqueuepromisejob integration-with-javascript-jobs hostmakejobcallback hostcalljobcallback",
  "let v=1;Promise.resolve(2).then(n=>print(n+v));v=3;",
  5
);
resources.script(
  "hostenqueuetimeoutjob generic-task-sources",
  "setTimeout((a,b)=>print(a+b),0,2,3);",
  5
);
resources.script("hostenqueuegenericjob", "queueMicrotask(()=>print(7));", 7);
resources.check(
  "hostenqueuefinalizationregistrycleanupjob",
  "reg.unregister(token)",
  true,
  "const reg=new FinalizationRegistry(()=>{});const token={};reg.register({},1,token);"
);
resources.check(
  "hostsystemutcepochnanoseconds",
  "Temporal.Now.instant().epochNanoseconds>0n",
  true
);
resources.check(
  "hostensurecancompilestrings(realm,-parameterstrings,-bodystring,-codestring,-compilationtype,-parameterargs,-bodyarg) javascript-specification-host-hooks",
  "new Function('x','return x+1')(3)",
  4
);
resources.check("hostgetcodeforeval(argument)", "eval('2+3')", 5);
resources.script(
  "the-hostensurecanaddprivateelement-implementation",
  "try{class Base{constructor(){return window;}}class Derived extends Base{#x=undefined;}new Derived();print('added');}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "TypeError"
);
resources.script(
  "unhandled-promise-rejections the-hostpromiserejectiontracker-implementation",
  "window.onunhandledrejection=e=>{e.preventDefault();print(e.reason);};Promise.reject('expected');",
  "expected"
);
resources.script(
  "runtime-script-errors",
  "window.onerror=(msg,url,line,col,e)=>{print(e.message);return true;};setTimeout(()=>{throw Error('expected');},0);",
  "expected"
);
resources.script(
  "fetching-scripts creating-scripts script-structs scripting-processing-model",
  `const s=document.createElement('script');s.src='data:text/javascript,window.answer%3D42';s.onload=()=>print(window.answer);document.head.append(s);`,
  42
);
resources.script(
  "hostloadimportedmodule integration-with-the-javascript-module-system module-specifier-resolution",
  "import('data:text/javascript,export%20default%207').then(m=>print(m.default));",
  7
);
resources.script(
  "hostgetsupportedimportattributes",
  "import('data:application/json,%7B%22n%22%3A7%7D',{with:{type:'json'}}).then(m=>print(m.default.n));",
  7
);
resources.script(
  "hostgetimportmetaproperties",
  "import('data:text/javascript,export%20default%20import.meta.url').then(m=>print(m.default.startsWith('data:')));",
  true
);
resources.script(
  "import-maps import-map-parse-results import-map-processing-model the-resolution-algorithm",
  `const map=document.createElement('script');map.type='importmap';map.textContent=JSON.stringify({imports:{sample:'data:text/javascript,export%20default%208'}});document.head.append(map);const script=document.createElement('script');script.type='module';window.receive=print;script.textContent="import x from 'sample';window.receive(x)";document.head.append(script);`,
  8
);
resources.check(
  "calling-scripts enabling-and-disabling-scripting definitions-3 introduction-11",
  "window.called",
  3,
  `const s=document.createElement('script');s.text='window.called=3';document.head.append(s);`
);
resources.check(
  "killing-scripts",
  "child.closed",
  true,
  frame + "child.setTimeout(()=>{},100);frame.remove();"
);
