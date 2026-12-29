import { verify } from "./api.ts";

const frame = `const a=document.createElement('iframe');document.body.append(a);const w=a.contentWindow;const d=a.contentDocument;`;
verify(
  [
    "Window.alert()",
    "Window.alert(message)",
    "Window.confirm(message)",
    "Window.prompt(message, default)"
  ],
  `const a=document.createElement('iframe');a.sandbox='allow-same-origin allow-scripts';document.body.append(a);const w=a.contentWindow;print(w.alert()===undefined && w.alert('message')===undefined && w.confirm('question')===false && w.prompt('question','default')===null);`
);

verify(
  ["event/Window.pagehide", "event/Document.visibilitychange"],
  frame +
    `let log='';w.addEventListener('pagehide',e=>{if(!e.persisted)log+='hide';});d.addEventListener('visibilitychange',()=>{if(d.hidden)log+='hidden';});a.remove();print(log==='hidehidden');`
);
verify(
  ["event/Window,HTMLElement.load"],
  `const f=document.createElement('iframe');f.onload=e=>print(e.target===f && !e.bubbles && f.contentDocument.readyState==='complete');document.body.append(f);`
);
verify(
  ["Document.open(url, name, features)"],
  frame +
    `d.body.textContent='preserved';const result=d.open('','_parent','');print(result===window && d.body.textContent==='preserved');`
);
verify(
  [
    "WindowOrWorkerGlobalScope.origin",
    "WindowOrWorkerGlobalScope.crossOriginIsolated",
    "WindowOrWorkerGlobalScope.isSecureContext"
  ],
  frame +
    `print(window.origin===location.origin && w.origin===window.origin && !window.crossOriginIsolated && w.isSecureContext===window.isSecureContext);`
);
verify(
  ["interface/NavigatorOnLine", "NavigatorOnLine.onLine"],
  frame + `print(navigator.onLine===true && w.navigator.onLine===navigator.onLine);`
);
verify(
  ["HTMLFrameElement.contentDocument", "HTMLFrameElement.contentWindow"],
  `const f=document.createElement('frame');const fs=document.createElement('frameset');fs.append(f);document.body.append(fs);print(f.contentDocument!==null && f.contentWindow.document===f.contentDocument && f.contentWindow.frameElement===f);`
);
verify(
  ["event/HTMLElement.select"],
  `const a=document.createElement('input');a.value='abc';document.body.append(a);a.addEventListener('select',e=>print(e.bubbles && a.selectionStart===0 && a.selectionEnd===3));a.select();`
);
verify(
  [
    "dictionary/SanitizerProcessingInstruction",
    "dict-member/SanitizerProcessingInstruction.target",
    "dict-member/SanitizerConfig.processingInstructions",
    "typedef/SanitizerPI",
    "Sanitizer.allowProcessingInstruction(pi)",
    "Sanitizer.removeProcessingInstruction(pi)"
  ],
  `const s=new Sanitizer({processingInstructions:['a',{target:'b'}]});const old=s.get();const removed=s.removeProcessingInstruction('a');const added=s.allowProcessingInstruction({target:'c'});const now=s.get().processingInstructions;print(removed && added && !s.allowProcessingInstruction('c') && old.processingInstructions[0].target==='a' && now.length===2 && now[0].target==='b' && now[1].target==='c');`
);
verify(
  ["dict-member/SanitizerConfig.removeProcessingInstructions"],
  `const s=new Sanitizer({removeProcessingInstructions:[{target:'a'}]});const r=s.allowProcessingInstruction('a');const a=s.removeProcessingInstruction('b');const list=s.get().removeProcessingInstructions;print(r && a && list.length===1 && list[0].target==='b');`
);
verify(
  ["HTMLFormElement.encoding"],
  `const f=document.createElement('form');f.encoding='multipart/form-data';const val=f.enctype;f.enctype='text/plain';print(val==='multipart/form-data' && f.encoding==='text/plain');`
);
verify(
  ["HTMLInputElement.files"],
  `const a=document.createElement('input');const empty=a.files===null;a.type='file';const dt=new DataTransfer();dt.items.add(new File(['abc'],'a.txt'));a.files=dt.files;print(empty && a.files.length===1 && a.files[0].name==='a.txt');`
);
verify(
  [
    "HTMLObjectElement.contentDocument",
    "HTMLObjectElement.contentWindow",
    "HTMLIFrameElement,HTMLEmbedElement,HTMLObjectElement.getSVGDocument()"
  ],
  `const obj=document.createElement('object');print(obj.contentDocument===null && obj.contentWindow===null && [obj,document.createElement('iframe'),document.createElement('embed')].every(a=>a.getSVGDocument()===null));`
);
verify(
  ["Window.originAgentCluster"],
  `const a=document.createElement('iframe');a.sandbox='allow-scripts';a.srcdoc='<script>parent.postMessage(originAgentCluster,"*")</script>';window.onmessage=e=>print(e.data===true && e.origin==='null');document.body.append(a);`
);
verify(
  ["event/Window.pageshow"],
  `const a=document.createElement('iframe');a.srcdoc='<script>window.onpageshow=e=>parent.postMessage(e.type+":"+e.persisted,"*")</script>';window.onmessage=e=>print(e.data==='pageshow:false');document.body.append(a);`
);
// HTML printing steps fire both events around the print operation.
verify(
  ["Window.print()", "event/Window.beforeprint", "event/Window.afterprint"],
  frame +
    `let log='';w.addEventListener('beforeprint',()=>{log+='before';});w.addEventListener('afterprint',()=>{print(log==='before');});w.print();`
);
