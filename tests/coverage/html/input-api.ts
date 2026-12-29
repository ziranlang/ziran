// What a page hears of its user: drags, preferred languages and the PDF viewer.
import { verify } from "./api.ts";

// Two boxes, of which the first can be dragged. The page takes a drop in the second.
// Rounds of a drag repeat while the mouse rests, so the log leaves repetitions out.
const boxes = `document.body.style.margin='0';document.body.innerHTML='<div id=a draggable=true style="width:100px;height:50px">A</div><div id=b style="width:100px;height:50px">B</div>';let log:string[]=[];let trusted=true;let guarded=true;
for(const type of ['dragstart','drag','dragenter','dragover','dragleave','drop','dragend'])document.addEventListener(type,event=>{const e=event as DragEvent;const data=e.dataTransfer!;const id=(e.target as HTMLElement).id;trusted=trusted && e.isTrusted && e.bubbles && e instanceof DragEvent && e.cancelable===(type!=='dragleave' && type!=='dragend');
if(type==='dragstart'){data.setData('text/plain','hello');data.effectAllowed='copyMove';}else if(type==='drop'){guarded=guarded && data.getData('text/plain')==='hello';}else{guarded=guarded && data.getData('text/plain')==='' && data.types.join()==='text/plain';}
if(type==='dragenter' || type==='dragover' || type==='drop'){e.preventDefault();data.dropEffect=type!=='drop' && refused?'none':'move';}
const entry=type+' '+id;if(type==='drag' ? !log.includes(entry) : log[log.length-1]!==entry && !(type==='dragover' && log.includes(entry)))log.push(entry);if(type==='dragend')finish(data.dropEffect);});`;
const steps =
  "wait 300\nmove 10 10\ndown\nmove 20 30\nwait 500\nmove 22 32\nwait 300\nmove 20 70\nwait 500\nmove 22 72\nwait 300\n";

verify(
  [
    "event/GlobalEventHandlers,Text.dragstart",
    "event/GlobalEventHandlers,Text.drag",
    "event/GlobalEventHandlers.dragenter",
    "event/GlobalEventHandlers.dragover",
    "event/GlobalEventHandlers.dragleave",
    "event/GlobalEventHandlers.drop",
    "event/GlobalEventHandlers,Text.dragend"
  ],
  `const refused=false;${boxes}function finish(effect:string){print(trusted && guarded && effect==='move' && log.join()==='dragstart a,drag a,dragenter a,dragover a,dragenter b,dragleave a,dragover b,drop b,dragend a');}`,
  undefined,
  steps + "up"
);
// Nothing drops where the page allows no operation. The target hears that it ends.
const failed = `function finish(effect:string){print(trusted && guarded && effect==='none' && log.join()==='dragstart a,drag a,dragenter a,dragover a,dragenter b,dragleave a,dragover b,dragleave b,dragend a');}`;
verify(
  ["sections/dnd.html#drag-and-drop-processing-model"],
  `const refused=true;${boxes}${failed}`,
  undefined,
  steps + "up"
);
// Escape gives the drag up in the same way. The standard sends dragleave here too,
// which Chromium leaves out when its automation cancels a drag.
verify(
  ["sections/dnd.html#dndevents"],
  `const refused=false;${boxes}${failed}`,
  undefined,
  steps + "key Escape\nup"
);
verify(
  ["event/Window,WorkerGlobalScope.languagechange"],
  `const url=URL.createObjectURL(new Blob(["onlanguagechange=e=>postMessage(e.isTrusted && e.target===self && !e.bubbles && !e.cancelable);postMessage('ready')"]));const worker=new Worker(url);let page=false;let inner=false;
function check(){if(page && inner){worker.terminate();print(true);page=false;}}
window.addEventListener('languagechange',e=>{page=e.isTrusted && e.target===window && !e.bubbles && !e.cancelable;check();});worker.onmessage=e=>{if(e.data!=='ready'){inner=e.data===true;check();}};`,
  undefined,
  "wait 1500\nlanguages de-DE,fr\nwait 1000"
);
// A PDF file opens inside the page, and the lists say so in the way old pages ask.
verify(
  [
    "interface/Plugin",
    "interface/MimeType",
    "Plugin.name",
    "Plugin.description",
    "Plugin.filename",
    "Plugin.length",
    "Plugin.item(index)",
    "Plugin.namedItem(name)",
    "MimeType.type",
    "MimeType.description",
    "MimeType.suffixes",
    "MimeType.enabledPlugin"
  ],
  `const scope=window as any;const plugins=[...navigator.plugins];const names=plugins.map(p=>p.name).join();const types=['application/pdf','text/pdf'];
const fine=navigator.pdfViewerEnabled && names==='PDF Viewer,Chrome PDF Viewer,Chromium PDF Viewer,Microsoft Edge PDF Viewer,WebKit built-in PDF' && plugins.every(p=>p instanceof scope.Plugin && p===navigator.plugins.namedItem(p.name) && p.description==='Portable Document Format' && p.filename==='internal-pdf-viewer' && p.length===2 && types.every((t,i)=>p.item(i)!.type===t && p.namedItem(t)!.type===t) && p.item(2)===null && p.namedItem('x')===null);
const kinds=[...navigator.mimeTypes];const listed=kinds.map(m=>m.type).join()===types.join() && kinds.every(m=>m instanceof scope.MimeType && m.description==='Portable Document Format' && m.suffixes==='pdf' && m.enabledPlugin===navigator.plugins[0]);
window.onmessage=e=>{const pages=e.data.pages;print(fine && listed && e.data.type==='application/pdf' && (!pages || pages==='267;134;255,0,0,255;255,255,255,255'));};const frame=document.createElement('iframe');frame.src='http://127.0.0.1:0/paper';document.body.append(frame);`
);
