import type { browserProbes } from "./browser.ts";

const counts = `const p=window.performance;const counts=p.eventCounts;`;
const observer = `const o=new window.ReportingObserver(()=>{}, {types:['permissions-policy-violation']});`;
const violation = `const frame=document.createElement('iframe');frame.allow="fullscreen 'none'";document.body.appendChild(frame);const w=frame.contentWindow! as Window & typeof globalThis;const o=new w.ReportingObserver(()=>{}, {types:['permissions-policy-violation']});try{o.observe();await w.document.body.requestFullscreen().catch(()=>{});const rows=o.takeRecords();if(rows.length!==1)throw Error('expected one fullscreen policy violation');`;
const finish = `}finally{o.disconnect();frame.remove();}`;

export function performanceReports({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "EventCounts",
    counts +
      `print(counts instanceof window.EventCounts,Object.prototype.toString.call(counts));`
  );
  run(
    "EventCounts.prototype",
    counts +
      `print(Object.getPrototypeOf(counts)===window.EventCounts.prototype,counts.constructor===window.EventCounts);`
  );
  run(
    "EventCounts.forEach",
    counts +
      `let n=0;counts.forEach((value,key,map)=>{if(map===counts&&map.get(key)===value&&value>=0)n++;});print(n>0,n===counts.size);`
  );
  run(
    "Performance.eventCounts",
    counts +
      `print(counts===p.eventCounts,counts.has('click'),counts.get('click'),counts.has('unknown'));`
  );
  run(
    "Performance.interactionCount",
    `const p=window.performance;const before=p.interactionCount;document.body.click();print(typeof before,p.interactionCount===before);`
  );
  run(
    "ReportingObserver",
    observer +
      `print(o instanceof window.ReportingObserver,Object.prototype.toString.call(o));`
  );
  run(
    "ReportingObserver.prototype",
    observer +
      `print(Object.getPrototypeOf(o)===window.ReportingObserver.prototype,o.constructor===window.ReportingObserver);`
  );
  run(
    "ReportingObserverOptions.buffered",
    violation +
      `const late=new w.ReportingObserver(()=>{},{buffered:true,types:['permissions-policy-violation']});late.observe();print(late.takeRecords().length);late.disconnect();` +
      finish,
    true
  );
  run(
    "ReportingObserverOptions.types",
    violation +
      `const filter=new w.ReportingObserver(()=>{},{types:['deprecation']});filter.observe();await w.document.body.requestFullscreen().catch(()=>{});print(o.takeRecords().length,filter.takeRecords().length);filter.disconnect();` +
      finish,
    true
  );
  for (const [name, body] of Object.entries({
    "ReportingObserver.observe": `print(rows.length);`,
    "ReportingObserver.takeRecords": `print(rows.length,o.takeRecords().length);`,
    "ReportingObserver.disconnect": `o.disconnect();await w.document.body.requestFullscreen().catch(()=>{});print(rows.length,o.takeRecords().length);`,
    "Report.type": `print(rows[0].type);`,
    "Report.body": `print(Object.prototype.toString.call(rows[0].body));`,
    "Report.url": `print(rows[0].url);`
  })) {
    run(name, violation + body + finish, true);
  }
}
