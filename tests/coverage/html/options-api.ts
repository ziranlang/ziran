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

// WHATWG HTML #dom-navigator-taintenabled and #dom-navigator-oscpu.
// This host exposes no additional OS information through oscpu.
verify(
  ["NavigatorID.taintEnabled()", "NavigatorID.oscpu"],
  `print(navigator.taintEnabled()===false && navigator.oscpu==='');`
);
// #dom-accesskeylabel requires an empty string when no shortcut is assigned.
verify(
  ["HTMLElement.accessKeyLabel"],
  `const a=document.createElement('button');document.body.append(a);a.accessKey='invalid';print(a.accessKeyLabel==='' && a.accessKey==='invalid');`
);
// #dom-media-getstartdate returns a new invalid date without a timeline offset.
verify(
  ["HTMLMediaElement.getStartDate()"],
  `const v=document.createElement('video');const a=v.getStartDate(),b=v.getStartDate();print(a!==b && a instanceof Date && Number.isNaN(a.getTime()) && Number.isNaN(b.getTime()));`
);
// #dom-texttrack-inbandmetadatatrackdispatchtype for a script-created track.
verify(
  ["TextTrack.inBandMetadataTrackDispatchType"],
  `const v=document.createElement('video');const track=v.addTextTrack('metadata','meta');print(track.inBandMetadataTrackDispatchType==='');`
);
// #dom-sanitizer-setjavascripturls returns whether the configuration changed.
verify(
  ["dict-member/SanitizerConfig.javascriptURLs", "Sanitizer.setJavascriptURLs(allow)"],
  `const a=document.createElement('div');const s=new Sanitizer({javascriptURLs:false});const h='<a href="javascript:alert(1)">one</a><a href="/two">two</a>';a.setHTMLUnsafe(h,{sanitizer:s});const filtered=!a.firstChild.hasAttribute('href') && a.lastChild.getAttribute('href')==='/two';const changed=s.setJavascriptURLs(true) && !s.setJavascriptURLs(true);a.setHTMLUnsafe(h,{sanitizer:s});const allowed=a.firstChild.hasAttribute('href');a.setHTML(h,{sanitizer:s});print(filtered && changed && allowed && !a.firstChild.hasAttribute('href'));`
);
verify(
  ["event/HTMLElement.beforematch"],
  `const a=document.createElement('div');a.hidden='until-found';a.innerHTML='<p id="found">target</p>';document.body.append(a);let seen=false;a.onbeforematch=e=>{seen=e.target===a && a.hasAttribute('hidden');};location.hash='found';setTimeout(()=>print(seen && !a.hasAttribute('hidden')),100);`
);
