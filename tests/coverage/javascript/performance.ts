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
