import type { browserProbes } from "./browser.ts";
// Chromium records the failed fetch for a blocked port without needing an HTTP
// service. Each probe runs in a fresh document with its own timing buffer.
export function resourceTiming({ run }: ReturnType<typeof browserProbes>) {
  const start = `const p=window.performance;const url='http://127.0.0.1:0/blocked';const entries=()=>p.getEntriesByName(url,'resource');const request=async()=>{try{await window.fetch(url);}catch(error){return (error as Error).name;}throw Error('unexpected fetch success');};let timer=0;const timeout=new Promise<never>((_,reject)=>{timer=window.setTimeout(()=>reject(Error('missing resource timing')),5000);});`;
  run(
    "Performance.clearResourceTimings",
    start +
      `const observed=new Promise<void>(resolve=>{const observer=new window.PerformanceObserver(list=>{if(list.getEntriesByName(url).length){observer.disconnect();resolve();}});observer.observe({type:'resource'});});try{const failed=await request();await Promise.race([observed,timeout]);const mark=p.mark('preserved');print(failed,entries().length);p.clearResourceTimings();print(entries().length,p.getEntriesByName(mark.name,'mark').length);}finally{window.clearTimeout(timer);}`,
    true
  );
  run(
    "Performance.setResourceTimingBufferSize",
    start +
      `p.setResourceTimingBufferSize(0);const full=new Promise<string>(resolve=>p.addEventListener('resourcetimingbufferfull',e=>resolve(e.type),{once:true}));try{const failed=await request();const event=await Promise.race([full,timeout]);print(failed,event,entries().length);}finally{window.clearTimeout(timer);}`,
    true
  );
}
