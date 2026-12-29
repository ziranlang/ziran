import { verify } from "./api.ts";

verify(
  ["interface/Worklet", "interface/WorkletGlobalScope"],
  `const c=new OfflineAudioContext(1,128,44100);const source="if(!(globalThis instanceof WorkletGlobalScope))throw new Error('wrong scope');registerProcessor('gain', class extends AudioWorkletProcessor {process(){return true;}});";const url=URL.createObjectURL(new Blob([source],{type:'text/javascript'}));c.audioWorklet.addModule(url).then(()=>{const a=new AudioWorkletNode(c,'gain');print(c.audioWorklet instanceof window.Worklet && a.port instanceof MessagePort);},()=>print(false));`
);
verify(
  ["dictionary/WorkletOptions", "dict-member/WorkletOptions.credentials"],
  `const c=new OfflineAudioContext(1,128,44100);const url=URL.createObjectURL(new Blob([''],{type:'text/javascript'}));c.audioWorklet.addModule(url,{credentials:'bad'}).then(()=>print(false),e=>print(e.name==='TypeError'));`
);
verify(["Document.domain"], `print(document.domain===location.hostname);`);
verify(
  ["dict-member/FocusOptions.focusVisible"],
  `const a=document.createElement('button');document.body.append(a);a.focus({focusVisible:false});const inactive=!a.matches(':focus-visible') && a.matches(':focus');a.blur();a.focus({focusVisible:true});print(inactive && a.matches(':focus-visible'));`
);
verify(
  ["dict-member/SetHTMLUnsafeOptions.runScripts"],
  `const a=document.createElement('div');document.body.append(a);a.setHTMLUnsafe('<script>window.mark=7</script>');const first=window.mark===undefined;a.setHTMLUnsafe('<script>window.mark=9</script>',{runScripts:true});print(first && window.mark===9);`
);

verify(
  ["SharedWorkerGlobalScope.close()"],
  `const url=URL.createObjectURL(new Blob(["onconnect=e=>{const p=e.ports[0];p.onmessage=m=>{p.postMessage(m.data);close();};};"],{type:'text/javascript'}));const w=new SharedWorker(url);let hits=0;w.port.onmessage=e=>{hits+=e.data;setTimeout(()=>{print(hits===1);w.port.close();URL.revokeObjectURL(url);},80);};w.port.postMessage(1);w.port.postMessage(2);`
);

function task(id: string, code: string) {
  verify(
    [id],
    `const url=URL.createObjectURL(new Blob([${JSON.stringify(code)}],{type:'text/javascript'}));const w=new Worker(url);w.onmessage=e=>{print(e.data);w.terminate();URL.revokeObjectURL(url);};`
  );
}

task(
  "WorkerGlobalScope.onerror",
  `self.onerror=(message,filename,line,column,error)=>{postMessage(message.includes('failure') && error.message==='failure');return true;};throw new Error('failure');`
);
verify(
  [
    "dictionary/SharedWorkerOptions",
    "dict-member/SharedWorkerOptions.extendedLifetime"
  ],
  `const url=URL.createObjectURL(new Blob(['onconnect=e=>e.ports[0].postMessage(self.name);'],{type:'text/javascript'}));const a=new SharedWorker(url,{name:'one',extendedLifetime:true});a.port.onmessage=e=>{const b=new SharedWorker(url,{name:'one',extendedLifetime:false});b.onerror=event=>{print(e.data==='one' && event.target===b);a.port.close();b.port.close();URL.revokeObjectURL(url);};b.port.onmessage=()=>print(false);};`
);
