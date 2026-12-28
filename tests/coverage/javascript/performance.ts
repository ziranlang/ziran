import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Compare explicit timestamps and relationships, never machine timings. Ignore
// unrelated navigation and resource entries created by the reference iframe.
export function performanceProbes(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const clock=window.performance;`;
  const mark =
    setup +
    `const first=clock.mark("start",{startTime:3,detail:{id:7}});
    const last=clock.mark("stop",{startTime:11});`;
  const measure =
    mark + `const span=clock.measure("span",{start:"start",end:"stop",detail:{id:9}});`;
  for (const [name, value] of [
    ["Performance", "clock"],
    ["PerformanceEntry", "first"],
    ["PerformanceMark", "first"],
    ["PerformanceMeasure", "span"]
  ]) {
    const init = value === "clock" ? setup : value === "first" ? mark : measure;
    run(name, init + `print(${value} instanceof ${name},document instanceof ${name});`);
    run(
      name + ".prototype",
      init + `print(${name}.prototype.isPrototypeOf(${value}));`
    );
  }
  group("Performance", setup, {
    now: `const first=clock.now();print(Number.isFinite(first),first>=0,clock.now()>=first);`,
    timeOrigin: `print(Number.isFinite(clock.timeOrigin),clock.timeOrigin>0,clock.timeOrigin===window.performance.timeOrigin);`,
    toJSON: `print(clock.toJSON().timeOrigin===clock.timeOrigin);`,
    getEntriesByType: `print(clock.getEntriesByType("navigation").length,clock.getEntriesByType("missing").length);`,
    mark: `const item=clock.mark("here",{startTime:5});print(item.name,item.startTime,item.entryType);
      for (const time of [-1,Infinity,NaN]) {
        try { clock.mark("bad",{startTime:time}); } catch(e) { print((e as Error).name); }
      }
      print(clock.getEntriesByName("bad").length);
      const separate=new PerformanceMark("alone",{startTime:9});
      print(separate.startTime,separate.detail===null,clock.getEntriesByName("alone").length);`
  });
  group("Performance", measure, {
    clearMarks: `clock.clearMarks("start");print(clock.getEntriesByType("mark").length);clock.clearMarks();print(clock.getEntriesByType("mark").length);`,
    clearMeasures: `print(clock.getEntriesByType("measure").length);clock.clearMeasures("span");print(clock.getEntriesByType("measure").length);`,
    getEntries: `clock.mark("earlier",{startTime:1});clock.mark("tie",{startTime:3});
      print(clock.getEntries().filter(e=>e.entryType==="mark").map(e=>e.name).join(","));`,
    getEntriesByName: `print(clock.getEntriesByName("span","measure")[0].duration,clock.getEntriesByName("span","mark").length);`,
    measure: `print(span.startTime,span.duration,span.name,span.entryType);
      clock.mark("start",{startTime:2});print(clock.measure("second","start","stop").duration);
      try {clock.measure("unknown","absent");} catch(e) {print((e as Error).name);}
      try {clock.measure("invalid",{start:1,end:3,duration:2});} catch(e) {print((e as Error).name);}
      print(clock.getEntriesByType("measure").length);`
  });
  group("PerformanceEntry", measure, {
    duration: `print(first.duration,span.duration);`,
    name: `print(first.name,span.name);`,
    entryType: `print(last.entryType,span.entryType);`,
    startTime: `print(last.startTime,span.startTime);`,
    toJSON: `const data=span.toJSON();print(data.name,data.startTime,data.duration,data.entryType);`
  });
  for (const [owner, entry, init] of [
    ["PerformanceMark", "first", mark],
    ["PerformanceMeasure", "span", measure]
  ]) {
    run(owner + ".detail", init + `print(${entry}.detail.id);`);
    run(
      owner + "Options.detail",
      setup +
        `const detail={id:3};const item=clock.${owner === "PerformanceMark" ? "mark" : "measure"}("entry",{detail,${owner === "PerformanceMark" ? "startTime:3" : "start:3,end:8"}});detail.id=8;print(item.detail.id,item.detail===detail);`
    );
  }
  run(
    "PerformanceMarkOptions.startTime",
    mark + `print(first.startTime,last.startTime);`
  );
  group("PerformanceMeasureOptions", mark, {
    duration: `const m=clock.measure("part",{duration:4,end:"stop"});print(m.startTime,m.duration);
      const next=clock.measure("next",{start:"start",duration:6});print(next.startTime,next.duration);
      try {clock.measure("bad",{duration:1});} catch(e) {print((e as Error).name);}
      try {clock.measure("bad",{start:-1});} catch(e) {print((e as Error).name);}`,
    start: `const m=clock.measure("part",{start:"start",end:8});print(m.startTime,m.duration);`,
    end: `const m=clock.measure("part",{start:5,end:"stop"});print(m.startTime,m.duration);`
  });
  const nav =
    setup +
    `const n=clock.getEntriesByType("navigation")[0] as PerformanceNavigationTiming;`;
  run("PerformanceNavigationTiming.type", nav + `print(n.type);`);
  run("PerformanceNavigationTiming.redirectCount", nav + `print(n.redirectCount);`);
  run(
    "WindowOrWorkerGlobalScope.performance",
    setup + `print(clock===performance,typeof clock.now);`
  );
}

export function performanceObservers(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const P=window.PerformanceObserver;const c=window.performance;`;
  const init = setup + `const o=new P(()=>{});`;
  const record = `const a=c.mark('later',{startTime:9});const b=c.mark('start',{startTime:2});const m=c.measure('start',{start:4,end:6});`;
  const names = `const names=(list:PerformanceEntry[])=>list.map(e=>e.entryType+':'+e.name).join();`;
  run(
    "PerformanceObserver",
    init +
      `print(o instanceof P, Object.prototype.toString.call(o));try{Reflect.apply(P,null,[()=>{}]);}catch(e){print((e as Error).name);}try{new P(null as any);}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceObserver.prototype",
    init +
      `print(Object.getPrototypeOf(o)===P.prototype,P.prototype.constructor===P);try{P.prototype.takeRecords.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceObserver.observe",
    init +
      `for(const options of [{},{entryTypes:['mark'],type:'mark'},{entryTypes:['mark'],buffered:true}]){try{const t=new P(()=>{});t.observe(options);print("accepted");t.disconnect();}catch(e){print((e as Error).name);}}o.observe({type:'mark'});try{o.observe({entryTypes:['measure']});}catch(e){print((e as Error).name);}o.observe({type:'measure'});` +
      record +
      `print(o.takeRecords().length);o.disconnect();`
  );
  run(
    "PerformanceObserver.disconnect",
    init +
      `o.observe({type:'mark'});c.mark('a');o.disconnect();c.mark('b');print(o.takeRecords().length);try{o.observe({entryTypes:['mark']});}catch(e){print((e as Error).name);}o.observe({type:'mark'});c.mark('c');print(o.takeRecords()[0].name);o.disconnect();`
  );
  run(
    "PerformanceObserver.takeRecords",
    init +
      names +
      `o.observe({entryTypes:['mark','measure']});` +
      record +
      `c.clearMarks();const batch=o.takeRecords();print(names(batch),batch[0]===a,batch[1]===b,o.takeRecords().length);o.disconnect();`
  );
  run(
    "PerformanceObserver.supportedEntryTypes",
    setup +
      `const kinds=P.supportedEntryTypes;print(kinds===P.supportedEntryTypes,Object.isFrozen(kinds),kinds.includes('mark'),kinds.includes('measure'),kinds.includes('navigation'),kinds.includes('x-not-an-entry'));`
  );
  const receive =
    setup +
    names +
    `let sync=true;let owner:PerformanceObserver;const pending=new Promise<PerformanceObserverEntryList>(resolve=>{owner=new P(function(this:PerformanceObserver,list,o){print(sync,this===o,o===owner,o.takeRecords().length);o.disconnect();resolve(list);});owner.observe({entryTypes:['mark','measure']});});` +
    record +
    `sync=false;const list=await pending;`;
  for (const [id, code] of Object.entries({
    "": `print(list instanceof window.PerformanceObserverEntryList,Object.prototype.toString.call(list));try{Reflect.construct(window.PerformanceObserverEntryList,[]);}catch(e){print((e as Error).name);}`,
    ".prototype": `const proto=window.PerformanceObserverEntryList.prototype;print(Object.getPrototypeOf(list)===proto);try{proto.getEntries.call({});}catch(e){print((e as Error).name);}`,
    ".getEntries": `const batch=list.getEntries();print(names(batch),batch[0]===b,batch[2]===a);batch.pop();print(list.getEntries().length);`,
    ".getEntriesByName": `print(names(list.getEntriesByName('start')),list.getEntriesByName('start','measure')[0]===m,list.getEntriesByName('none').length);`,
    ".getEntriesByType": `print(names(list.getEntriesByType('mark')),list.getEntriesByType('measure')[0]===m,list.getEntriesByType('missing').length);`
  })) {
    run("PerformanceObserverEntryList" + id, receive + code, true);
  }
  run(
    "PerformanceObserverInit.buffered",
    init +
      names +
      record +
      `o.observe({type:'mark',buffered:true});print(names(o.takeRecords()));o.observe({type:'measure',buffered:false});print(o.takeRecords().length);o.disconnect();`
  );
  run(
    "PerformanceObserverInit.entryTypes",
    init +
      names +
      `o.observe({entryTypes:['measure','mark','mark','unknown']});o.observe({entryTypes:['measure']});` +
      record +
      `print(names(o.takeRecords()));o.disconnect();`
  );
  run(
    "PerformanceObserverInit.type",
    init +
      names +
      `o.observe({type:'mark'});o.observe({type:'mark'});` +
      record +
      `print(names(o.takeRecords()));o.disconnect();`
  );
}

export function navigationTimingProbes(p: Probes) {
  const { run } = browserProbes(p);
  const base = `const p=window.performance;const n=p.getEntriesByType('navigation')[0] as PerformanceNavigationTiming;const t=p.timing;const h=p.navigation;`;
  const realm = `const frame=document.createElement('iframe');document.body.appendChild(frame);const child=frame.contentWindow!.performance;`;
  for (const [type, target, member] of [
    ["PerformanceTiming", "t", "navigationStart"],
    ["PerformanceNavigation", "h", "type"],
    ["PerformanceResourceTiming", "n", "initiatorType"],
    ["PerformanceNavigationTiming", "n", "domComplete"]
  ]) {
    const setup = base + `const C=window.${type};const value=${target};`;
    run(
      type,
      setup +
        realm +
        `print(value instanceof C,child.${target === "n" ? `getEntriesByType('navigation')[0]` : target === "t" ? "timing" : "navigation"} instanceof C);try{Reflect.construct(C,[]);}catch(e){print((e as Error).name);}`
    );
    run(
      type + ".prototype",
      setup +
        `const proto=C.prototype;print(proto.isPrototypeOf(value),proto.constructor===C);const read=Object.getOwnPropertyDescriptor(proto,'${member}')!.get!;print(read.call(value)===value.${member});try{read.call({});}catch(e){print((e as Error).name);}`
    );
  }
  for (const key of ["timing", "navigation"]) {
    run(
      "Performance." + key,
      base +
        realm +
        `const first=p.${key};print(first===p.${key},first!==child.${key},Reflect.set(p,'${key}',null),p.${key}===first);`
    );
  }
  for (const key of [
    "TYPE_NAVIGATE",
    "TYPE_RELOAD",
    "TYPE_BACK_FORWARD",
    "TYPE_RESERVED"
  ]) {
    run(
      "PerformanceNavigation." + key,
      base +
        `const C=window.PerformanceNavigation;print(C.${key},h.${key},C.prototype.${key},Reflect.set(h,'${key}',999),h.${key});`
    );
  }
  for (const key of ["type", "redirectCount"]) {
    run(
      "PerformanceNavigation." + key,
      base +
        `print(h.${key},h.toJSON().${key}===h.${key},Reflect.set(h,'${key}',-1),h.${key});`
    );
  }
  run(
    "PerformanceNavigation.toJSON",
    base +
      `const one=h.toJSON();print(one!==h.toJSON(),Object.keys(one).sort().join(),one.type,one.redirectCount);try{h.toJSON.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceTiming.toJSON",
    base +
      `const one=t.toJSON();print(one!==t.toJSON(),Object.keys(one).sort().join());one.navigationStart=-1;print(t.navigationStart>0);try{t.toJSON.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceNavigationTiming.toJSON",
    base +
      `const one=n.toJSON();print(one!==n.toJSON(),one.type,one.redirectCount,one.entryType,one.domInteractive===n.domInteractive,one.duration===n.loadEventEnd,one.responseEnd===n.responseEnd);print(one.serverTiming===n.serverTiming,Object.isFrozen(one.serverTiming),n instanceof window.PerformanceEntry,n instanceof window.PerformanceResourceTiming);try{n.toJSON.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceResourceTiming.toJSON",
    base +
      `const serialize=window.PerformanceResourceTiming.prototype.toJSON;const one=serialize.call(n);print(one!==n.toJSON(),one.entryType,one.initiatorType,one.startTime,one.transferSize,one.responseEnd===n.responseEnd);print('type' in one,'domComplete' in one,one.serverTiming===n.serverTiming);try{serialize.call({});}catch(e){print((e as Error).name);}`
  );
  const phases = [
    "unloadEventStart",
    "unloadEventEnd",
    "domInteractive",
    "domContentLoadedEventStart",
    "domContentLoadedEventEnd",
    "domComplete",
    "loadEventStart",
    "loadEventEnd"
  ];
  const milestones = [
    "navigationStart",
    "domLoading",
    "responseEnd",
    ...phases.slice(2)
  ];
  const resource = [
    "redirectStart",
    "redirectEnd",
    "fetchStart",
    "domainLookupStart",
    "domainLookupEnd",
    "connectStart",
    "secureConnectionStart",
    "connectEnd",
    "requestStart",
    "responseStart",
    "responseEnd"
  ];
  // Initial about:blank has no network, redirects or previous document. Compare
  // live phase ordering and serialization instead of absolute browser timings.
  for (const key of [...resource, ...phases, "navigationStart", "domLoading"]) {
    const i = milestones.indexOf(key);
    const check =
      i < 0
        ? "print(v);"
        : i === 0
          ? `print(v>0,v<=Date.now());`
          : `print(v>=t.${milestones[i - 1]},v<=t.loadEventEnd);`;
    if (
      ![
        "navigationStart",
        "domComplete",
        "redirectStart",
        "domLoading",
        "loadEventEnd"
      ].includes(key)
    ) {
      run(
        "PerformanceTiming." + key,
        base +
          `const v=t.${key};print(Number.isSafeInteger(v),v===t.toJSON().${key},Reflect.set(t,'${key}',-1),t.${key}===v);` +
          check
      );
    }
  }
  for (const key of [
    ...resource,
    ...phases,
    "workerStart",
    "transferSize",
    "encodedBodySize",
    "decodedBodySize",
    "responseStatus"
  ]) {
    const type = phases.includes(key)
      ? "PerformanceNavigationTiming"
      : "PerformanceResourceTiming";
    const i = milestones.indexOf(key);
    const check =
      i < 0
        ? "print(v);"
        : `print(v>=${key === "responseEnd" ? "n.startTime" : `n.${milestones[i - 1]}`},v<=n.duration,n.duration===n.loadEventEnd);`;
    if (key !== "domInteractive") {
      run(
        type + "." + key,
        base +
          `const v=n.${key};print(Number.isFinite(v),v===n.toJSON().${key},Reflect.set(n,'${key}',-1),n.${key}===v);` +
          check
      );
    }
  }
  for (const key of ["initiatorType", "nextHopProtocol"]) {
    run(
      "PerformanceResourceTiming." + key,
      base +
        `const v=n.${key};print(typeof v,v,v===n.toJSON().${key},Reflect.set(n,'${key}','changed'),v===n.${key});`
    );
  }
  run(
    "PerformanceResourceTiming.serverTiming",
    base +
      `const list=n.serverTiming;print(Array.isArray(list),Object.isFrozen(list),list===n.serverTiming,list.length,n.toJSON().serverTiming.length);`
  );
  run(
    "PerformanceTiming.domLoading",
    base +
      `const v=t.domLoading;print(Number.isSafeInteger(v),v===t.toJSON().domLoading,Reflect.set(t,'domLoading',-1),t.domLoading===v);print(v>=t.navigationStart,v<=t.loadEventEnd);print(p.measure('loading','domLoading','domLoading').duration);`
  );
  const load = `const frame=document.createElement('iframe');const ready=new Promise<void>(resolve=>{frame.onload=()=>resolve();});
 frame.srcdoc=\`<!doctype html><body><script>
 const t=window.performance.timing;
 document.body.id=document.readyState+':'+(t.domInteractive===0)+':'+(t.loadEventEnd===0);
 document.addEventListener('readystatechange',e=>{document.body.id+=':state-'+document.readyState+':'+(e.target===document&&e.isTrusted);});
 document.addEventListener('DOMContentLoaded',e=>{document.body.id+=':'+ (e.target===document&&e.isTrusted&&e.bubbles);document.body.id+=':'+document.readyState+':'+(t.domContentLoadedEventStart>0)+':'+(t.domContentLoadedEventEnd===0);});
 window.addEventListener('load',e=>{document.body.id+=':'+(e.target===document&&e.currentTarget===window&&e.isTrusted&&!e.bubbles);document.body.id+=':'+document.readyState+':'+(t.loadEventStart>0)+':'+(t.loadEventEnd===0);});
 </script>\`;
 document.body.appendChild(frame);await ready;
 const child=frame.contentWindow!;const p=child.performance;const t=p.timing;const n=p.getEntriesByType('navigation')[0] as PerformanceNavigationTiming;`;
  run(
    "PerformanceTiming.loadEventEnd",
    load +
      `print(child.document.body.id);print(t.loadEventEnd>0,t.loadEventEnd>=t.loadEventStart,n.duration===n.loadEventEnd,n.loadEventEnd>=n.loadEventStart,child.document.readyState);`,
    true
  );
  run(
    "PerformanceNavigationTiming.domInteractive",
    load +
      `const read=Object.getOwnPropertyDescriptor(window.PerformanceNavigationTiming.prototype,'domInteractive')!.get!;print(read.call(n)===n.domInteractive,n.domInteractive>=n.responseEnd,n.domContentLoadedEventStart>=n.domInteractive,n.domContentLoadedEventEnd<=n.domComplete);`,
    true
  );
  const setup = `const p=window.performance;const t=p.timing;`;
  run(
    "PerformanceTiming.navigationStart",
    setup +
      `const start=t.navigationStart;print(Number.isSafeInteger(start),start>0,start<=Date.now(),Reflect.set(t,'navigationStart',-1),t.navigationStart===start);for(const make of [()=>p.mark('navigationStart'),()=>new window.PerformanceMark('navigationStart')]){try{make();}catch(e){print((e as Error).name);}}print(p.measure('start','navigationStart','navigationStart').duration);`
  );
  run(
    "PerformanceTiming.domComplete",
    base +
      `const end=t.domComplete;print(end>=t.domContentLoadedEventEnd,end<=t.loadEventStart,t.toJSON().domComplete===end);const m=p.measure('ready',{start:'navigationStart',end:'domComplete'});print(m.startTime,m.duration>=0,m.duration<=p.now());`
  );
  run(
    "PerformanceTiming.redirectStart",
    setup +
      `print(t.redirectStart,t.toJSON().redirectStart,Reflect.set(t,'redirectStart',1));try{p.measure('redirect','redirectStart');}catch(e){print((e as Error).name);}print(p.getEntriesByName('redirect').length);`
  );
  const server = `const C=window.PerformanceServerTiming;const proto=C.prototype;`;
  run(
    "PerformanceServerTiming",
    server +
      `print(typeof C,C.name,C.length);try{Reflect.construct(C,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "PerformanceServerTiming.prototype",
    server +
      `const f=document.createElement('iframe');document.body.appendChild(f);const other=(f.contentWindow! as Window & typeof globalThis).PerformanceServerTiming;print(proto.constructor===C,proto!==other.prototype,Object.prototype.toString.call(proto),Object.keys(proto).sort().join());`
  );
  for (const key of ["name", "description", "duration"]) {
    run(
      "PerformanceServerTiming." + key,
      server +
        `const descriptor=Object.getOwnPropertyDescriptor(proto,'${key}')!;const read=descriptor.get!;print(descriptor.enumerable,descriptor.configurable,descriptor.set===undefined,read.name,read.length);for(const object of [Object.create(proto),window.performance.getEntriesByType('navigation')[0]]){try{read.call(object);}catch(e){print((e as Error).name);}}`
    );
  }
  run(
    "PerformanceServerTiming.toJSON",
    server +
      `const method=proto.toJSON;print(method.name,method.length);try{method.call(Object.create(proto));}catch(e){print((e as Error).name);}`
  );
}
