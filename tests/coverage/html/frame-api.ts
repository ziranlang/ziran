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
verify(
  ["Window.focus()", "Window.blur()"],
  frame +
    `w.focus();const inner=document.activeElement===a;w.blur();const kept=document.activeElement===a;window.focus();print(inner && kept && document.activeElement===document.body);`
);
verify(
  ["event/Window.unload"],
  frame +
    `let log='';w.onpagehide=e=>{log+=e.type;};w.onunload=e=>{if(!e.cancelable)log+=e.type;};a.remove();print(log==='pagehideunload');`
);
verify(
  [
    "event/Window.beforeunload",
    "BeforeUnloadEvent.returnValue",
    "interface/BeforeUnloadEvent",
    "callback/OnBeforeUnloadEventHandlerNonNull",
    "typedef/OnBeforeUnloadEventHandler"
  ],
  frame +
    `let ok=false;w.onbeforeunload=e=>{ok=e instanceof w.BeforeUnloadEvent && e.type==='beforeunload' && e.cancelable && e.returnValue==='';e.returnValue='leave';ok=ok && e.returnValue==='leave';return 'leave';};a.onload=()=>print(ok);a.srcdoc='<p>next</p>';`
);
verify(
  ["Window.stop()"],
  frame +
    `d.open();d.write('<p>before</p>');const loading=d.readyState==='loading';let log='';d.onreadystatechange=()=>{log+=d.readyState;};w.onload=()=>{log+='load';};w.stop();d.close();print(loading && log==='complete' && d.readyState==='complete' && d.body.textContent==='before');`
);
verify(
  [
    "Origin.opaque",
    "interface/Origin",
    "constructor/Origin.new Origin()",
    "Origin.from(value)",
    "Origin.isSameOrigin(other)",
    "Origin.isSameSite(other)"
  ],
  `const a=new window.Origin();const b=window.Origin.from('https://a.example.com:443/path');const c=window.Origin.from('https://b.example.com:444/');const d=window.Origin.from('http://a.example.com');print(a instanceof window.Origin && a.opaque && a.isSameOrigin(a) && window.Origin.from(a)!==a && window.Origin.from(a).isSameOrigin(a) && !a.isSameOrigin(new window.Origin()) && !b.opaque && b.isSameOrigin(window.Origin.from('https://a.example.com')) && !b.isSameOrigin(c) && b.isSameSite(c) && !b.isSameSite(d) && !window.Origin.from('https://a.co.uk').isSameSite(window.Origin.from('https://b.co.uk')));`
);
verify(
  ["Window.close()"],
  `const popup=window.open('http://127.0.0.1:0/bars','_blank');const opened=popup!==null && !popup.closed;popup.close();print(opened && popup.closed);`
);
verify(
  ["event/Window.pagereveal"],
  `const a=document.createElement('iframe');a.srcdoc='<script>window.onpagereveal=e=>parent.postMessage(e.type+":"+(e.viewTransition===null),"*")</script>';window.onmessage=e=>print(e.data==='pagereveal:true');document.body.append(a);`
);
verify(
  ["event/Window.pageswap"],
  `const a=document.createElement('iframe');document.body.append(a);const w=a.contentWindow;let seen=false;w.addEventListener('pageswap',e=>{seen=e.type==='pageswap' && e.viewTransition===null;});a.onload=()=>print(seen);a.srcdoc='<p>next</p>';`
);
