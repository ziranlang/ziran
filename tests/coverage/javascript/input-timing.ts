import type { secureBrowser } from "./secure-browser.ts";
// First-input entries have no minimum duration. The private page receives a
// browser keyboard event with the button focused, without a synthetic delay.
const start = `const host=window.parent as Window & typeof globalThis;if(typeof host.PerformanceEventTiming!=='function')throw Error('Missing PerformanceEventTiming');const button=host.document.createElement('button');host.document.body.appendChild(button);button.focus();button.addEventListener('keydown',()=>{button.textContent='pressed';},{once:true});try{const response=await host.fetch('/probe/keydown',{method:'POST'});if(response.status!==204)throw Error(await response.text());const event=await new Promise<PerformanceEventTiming>((resolve,reject)=>{const deadline=host.performance.now()+5000;function read(){const entry=host.performance.getEntriesByType('first-input')[0];if(entry instanceof host.PerformanceEventTiming&&entry.name==='keydown')resolve(entry);else if(host.performance.now()>deadline)reject(Error('Missing first input'));else host.requestAnimationFrame(read);}read();});`;
const end = `}finally{button.remove();}`;

export function inputTiming({ group }: ReturnType<typeof secureBrowser>) {
  group(
    "PerformanceEventTiming",
    start,
    {
      cancelable: `print(event.name,event.cancelable,event.toJSON().cancelable===event.cancelable);`,
      interactionId: `print(Number.isInteger(event.interactionId),event.interactionId>0,event.toJSON().interactionId===event.interactionId);`,
      processingStart: `print(event.processingStart>=event.startTime,event.processingStart<=event.processingEnd);`,
      processingEnd: `print(event.processingEnd>=event.processingStart,event.processingEnd<=host.performance.now());`,
      target: `print(event.target===button,event.target===host.document.activeElement);`,
      toJSON: `const data=event.toJSON();print(data!==event.toJSON(),data.entryType,data.name,data.processingStart===event.processingStart,'target' in data);`
    },
    end
  );
}
