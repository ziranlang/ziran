import type { browserProbes } from "./browser.ts";
// Use an initially empty child document so earlier paints in the runner do not count.
const child = `const frame=document.createElement('iframe');document.body.appendChild(frame);try{const w=frame.contentWindow! as Window & typeof globalThis;const d=w.document;`;
const text = `const target=d.createElement('div');target.textContent='Visible heading';target.style.fontSize='32px';`;
const image = `const target=d.createElement('img');target.src='data:image/svg+xml,'+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="150" height="90"><rect width="150" height="90" fill="blue"/><circle r="45" cx="75" cy="45" fill="red"/></svg>');`;

export function paintTiming({ run }: ReturnType<typeof browserProbes>) {
  function observe(name: string, body: string, largest = false, useImage = false) {
    const kind = largest ? "largest-contentful-paint" : "paint";
    const type = largest ? "LargestContentfulPaint" : "PerformancePaintTiming";
    const match = largest
      ? `item.element===target`
      : `item.name==='first-contentful-paint'`;
    run(
      name,
      child +
        (useImage ? image : text) +
        `target.id='heading';const entry=await new Promise<${type}>((resolve,reject)=>{const observer=new w.PerformanceObserver(list=>{for(const value of list.getEntries()){const item=value as ${type};if(${match}){print(list instanceof window.PerformanceObserverEntryList,list instanceof w.PerformanceObserverEntryList,list.getEntriesByType('${kind}').includes(item));observer.disconnect();window.clearTimeout(timer);resolve(item);}}});const timer=window.setTimeout(()=>{observer.disconnect();reject(Error('missing ${kind}'));},5000);observer.observe({type:'${kind}',buffered:true});d.body.appendChild(target);});` +
        body +
        `}finally{frame.remove();}`,
      true
    );
  }
  observe(
    "PerformancePaintTiming",
    `print(entry instanceof window.PerformancePaintTiming,entry instanceof w.PerformancePaintTiming,w.performance.getEntriesByName(entry.name).includes(entry),entry.name,entry.entryType);`
  );
  observe(
    "PerformancePaintTiming.prototype",
    `print(Object.getPrototypeOf(entry)===window.PerformancePaintTiming.prototype,entry.constructor===window.PerformancePaintTiming);`
  );
  observe(
    "PerformancePaintTiming.toJSON",
    `const json=entry.toJSON();print(json.name,json.startTime===entry.startTime,json.duration);`
  );
  observe(
    "PaintTimingMixin.paintTime",
    `print(typeof entry.paintTime,entry.paintTime>0,entry.paintTime===entry.toJSON().paintTime);`
  );
  observe(
    "PaintTimingMixin.presentationTime",
    `print(typeof entry.presentationTime,entry.presentationTime===entry.startTime,entry.presentationTime===entry.toJSON().presentationTime);`
  );
  for (const [name, body] of Object.entries({
    LargestContentfulPaint: `print(entry instanceof window.LargestContentfulPaint,entry instanceof w.LargestContentfulPaint,entry.entryType);`,
    "LargestContentfulPaint.prototype": `print(Object.getPrototypeOf(entry)===window.LargestContentfulPaint.prototype,entry.constructor===window.LargestContentfulPaint);`,
    "LargestContentfulPaint.element": `print(entry.element===d.getElementById('heading'),entry.element!.textContent);`,
    "LargestContentfulPaint.id": `print(entry.id,entry.id===target.id);`,
    "LargestContentfulPaint.renderTime": `print(entry.renderTime>0,entry.renderTime===entry.startTime);`,
    "LargestContentfulPaint.size": `print(Number.isFinite(entry.size),entry.size>0,entry.size===entry.toJSON().size);`,
    "LargestContentfulPaint.toJSON": `const json=entry.toJSON();print(json.entryType,json.id,json.renderTime===entry.renderTime,json.size===entry.size);`
  })) {
    observe(name, body, true);
  }
  observe(
    "LargestContentfulPaint.url",
    `print(entry.url.startsWith('data:image/svg+xml'),entry.url===entry.toJSON().url);`,
    true,
    true
  );
  observe(
    "LargestContentfulPaint.loadTime",
    `print(entry.loadTime>0,entry.loadTime<=entry.renderTime,entry.loadTime===entry.toJSON().loadTime);`,
    true,
    true
  );
}
