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
