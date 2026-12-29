// Behavior that the host starts: lost backing stores, network changes, memory
// that a receiver cannot read, and contents that move by the clock.
import { verify } from "./api.ts";

const wait = "const wait=(t:number)=>new Promise<void>(done=>setTimeout(done,t));";

verify(
  [
    "event/HTMLElement,OffscreenCanvas.contextlost",
    "event/HTMLElement,OffscreenCanvas.contextrestored"
  ],
  `${wait}async function check(canvas:any){const context=canvas.getContext('2d');let log='';canvas.oncontextlost=(e:any)=>{log+=e.type+e.cancelable+context.isContextLost()+';';};canvas.addEventListener('contextrestored',(e:any)=>{log+=e.type+e.cancelable+context.isContextLost()+';';});canvas.width=100000;canvas.height=100000;context.fillRect(0,0,1,1);await wait(300);log+=context.isContextLost()+';';canvas.width=10;canvas.height=10;context.fillRect(0,0,1,1);await wait(300);context.fillRect(0,0,1,1);return log==='contextlosttruetrue;true;contextrestoredfalsefalse;' && !context.isContextLost() && context.getImageData(0,0,1,1).data[3]===255;}async function run(){const element=await check(document.createElement('canvas'));const offscreen=await check(new OffscreenCanvas(4,4));const kept=document.createElement('canvas');const context=kept.getContext('2d')!;let restored=false;kept.oncontextlost=e=>{e.preventDefault();};kept.oncontextrestored=()=>{restored=true;};kept.width=kept.height=100000;context.fillRect(0,0,1,1);await wait(300);kept.width=kept.height=10;context.fillRect(0,0,1,1);await wait(300);print(element && offscreen && !restored && context.isContextLost());}run();`
);
verify(
  ["enum-value/CanvasColorType.float16"],
  `function make(colorType:any):any{const canvas=document.createElement('canvas');canvas.width=canvas.height=2;return canvas.getContext('2d',{colorType} as any);}const Data=ImageData as any;const wide={pixelFormat:'rgba-float16'};const read=(context:any,x:number)=>context.getImageData(x,x,1,1,wide).data;const small=make('unorm8');const exact=make('float16');for(const context of [small,exact]){context.putImageData(new Data(new Float16Array([0.123,0.4567,0.891,1]),1,1,wide),0,0);context.globalAlpha=0.3;context.fillRect(1,1,1,1);}const want=new Float16Array([0.123,0.4567,0.891,1,0.3]);let same=true;for(let i=0;i<4;i++)same=same && read(exact,0)[i]===want[i];let invalid='';try{make('float32');}catch(e:any){invalid=e.name;}print(exact.getContextAttributes().colorType==='float16' && small.getContextAttributes().colorType==='unorm8' && same && read(small,0)[0]!==want[0] && read(exact,1)[3]===want[4] && read(small,1)[3]!==want[4] && exact.getImageData(1,1,1,1).data[3]===77 && invalid==='TypeError');`
);
verify(
  ["HTMLMarqueeElement.start()", "HTMLMarqueeElement.stop()"],
  `${wait}async function run(){const marquee=document.createElement('marquee') as any;marquee.style.width='200px';marquee.trueSpeed=true;marquee.scrollDelay=20;marquee.scrollAmount=2;marquee.innerHTML='<span>abc</span>';document.body.append(marquee);const text=marquee.firstElementChild;const place=()=>text.getBoundingClientRect().x;await wait(300);const a=place();await wait(300);const b=place();marquee.stop();await wait(100);const c=place();await wait(200);const d=place();marquee.stop();marquee.start();await wait(300);const e=place();print(b<a-15 && b>a-60 && c===d && c<=b && e<d-15 && e>d-60);}run();`
);
verify(
  ["DataTransfer.setDragImage(image, x, y)"],
  `const transfer=new DataTransfer();transfer.setData('text/plain','kept');const image=document.createElement('img');const errors:string[]=[];const call=transfer.setDragImage as any;const none=call.call(transfer,image,-4.7,'9');for(const values of [[],[image,1],[null,0,0],[document.createTextNode('text'),0,0],[image,{valueOf(){throw new RangeError('stop');}},0]]){try{call.apply(transfer,values);errors.push('none');}catch(e:any){errors.push(e.name);}}print(none===undefined && errors.join()==='TypeError,TypeError,TypeError,TypeError,RangeError' && transfer.getData('text/plain')==='kept' && transfer.types.length===1 && !image.isConnected);`
);
verify(
  [
    "event/Window,MessagePort,BroadcastChannel,DedicatedWorkerGlobalScope,Worker,ServiceWorkerContainer.messageerror"
  ],
  `const code="onconnect=e=>{const p=e.ports[0];p.onmessage=()=>p.postMessage('read');p.onmessageerror=m=>p.postMessage(m.type+(m.data===null)+(m instanceof MessageEvent));p.postMessage('ready')}";const worker=new SharedWorker(URL.createObjectURL(new Blob([code],{type:'text/javascript'})));const frame=document.createElement('iframe');frame.setAttribute('sandbox','allow-scripts');frame.srcdoc="<script>onmessageerror=e=>parent.postMessage(e.type+(e.data===null)+(e instanceof MessageEvent),'*');onmessage=()=>parent.postMessage('read','*');parent.postMessage('ready','*')</script>";const log:Record<string,string>={worker:'',frame:''};function hear(name:string,data:string,send:(value:any)=>void){log[name]+=data+';';if(data==='ready'){send(new SharedArrayBuffer(4));send(1);}if(log.worker.length>=32 && log.frame.length>=32)print(log.worker===log.frame && log.frame==='ready;messageerrortruetrue;read;');}worker.port.onmessage=e=>hear('worker',e.data,v=>worker.port.postMessage(v));window.onmessage=e=>hear('frame',e.data,v=>frame.contentWindow!.postMessage(v,'*'));document.body.append(frame);`,
  "isolated"
);
verify(
  ["event/Window,WorkerGlobalScope.offline", "event/Window,WorkerGlobalScope.online"],
  `let log='';const frame=document.createElement('iframe');document.body.append(frame);for(const type of ['offline','online']){window.addEventListener(type,e=>{log+=e.type+navigator.onLine+(e.target===window && !e.bubbles && !e.cancelable)+';';});frame.contentWindow!.addEventListener(type,()=>{log+='frame;';});}const start=navigator.onLine;const timer=setInterval(()=>{if(log.split(';').length===5){clearInterval(timer);print(start && log==='offlinefalsetrue;frame;onlinetruetrue;frame;');}},50);setTimeout(()=>{clearInterval(timer);if(log.split(';').length!==5)print('missing '+start+log);},6000);`,
  "network"
);
verify(
  ["event/HTMLMediaElement.stalled"],
  `let turns=0;const timer=setInterval(()=>{turns++;},50);const media=document.createElement('audio');let log='';let done=false;for(const type of ['loadstart','stalled','error','loadedmetadata'])media.addEventListener(type,()=>{log+=type+media.networkState+';';});function tone(){const other=document.createElement('audio');other.addEventListener('error',()=>{log+='failed';});other.addEventListener('loadedmetadata',()=>{done=true;clearInterval(timer);print(log==='loadstart2;stalled2;' && turns>40 && Math.abs(other.duration-0.1)<0.001);});const missing=document.createElement('source');missing.src='http://127.0.0.1:0/none.wav';const source=document.createElement('source');source.src='http://127.0.0.1:0/tone.wav';other.append(missing,source);}media.addEventListener('stalled',()=>{setTimeout(()=>{media.removeAttribute('src');media.load();tone();},100);});media.crossOrigin='anonymous';media.preload='auto';media.src='http://127.0.0.1:0/stalled.wav';setTimeout(()=>{clearInterval(timer);if(!done)print('missing '+log);},8000);`
);
verify(
  [
    "interface/NotRestoredReasons",
    "interface/NotRestoredReasonDetails",
    "NotRestoredReasonDetails.reason",
    "NotRestoredReasons.reasons",
    "NotRestoredReasons.url"
  ],
  `window.onmessage=e=>{const d=e.data;print(d.type==='2back_forward' && d.length===2 && d.interfaces && d.frozen && d.json && d.texts.includes('non-trivial-browsing-context-group') && d.src===null && d.id===null && d.name===null && d.url==='http://127.0.0.1:0/session' && d.children.length===0);};window.open('http://127.0.0.1:0/session','_blank');`
);
// Chromium leaves the list of frames empty for a page it never meant to keep. The
// standard lists each frame, and hides the document of one from another origin.
verify(
  [
    "NotRestoredReasons.children",
    "NotRestoredReasons.src",
    "NotRestoredReasons.id",
    "NotRestoredReasons.name"
  ],
  `window.onmessage=e=>{const [part,other]=e.data.children;print(e.data.children.length===2 && part.src==='/leaf' && part.id==='part' && part.name==='child' && part.url==='http://127.0.0.1:0/leaf' && part.reasons===0 && part.children===0 && other.src.endsWith('/leaf') && other.id==='other' && other.name===null && other.url===null && other.reasons===null && other.children===null);};window.open('http://127.0.0.1:0/session-frames','_blank');`
);
