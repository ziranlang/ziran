import { verify } from "./api.ts";

verify(
  [
    "interface/CloseWatcher",
    "CloseWatcher.oncancel",
    "CloseWatcher.onclose",
    "CloseWatcher.requestClose()",
    "event/CloseWatcher,HTMLElement.close"
  ],
  `const w=new CloseWatcher();let log='';w.oncancel=e=>{log+=e.type;};w.onclose=e=>{log+=e.type;};w.requestClose();w.requestClose();print(log==='cancelclose');`
);
verify(
  [
    "dictionary/CloseWatcherOptions",
    "dict-member/CloseWatcherOptions.signal",
    "CloseWatcher.close()",
    "CloseWatcher.destroy()"
  ],
  `const c=new AbortController();let n=0;const a=new CloseWatcher({signal:c.signal});a.onclose=()=>n++;c.abort();a.close();const b=new CloseWatcher();b.onclose=()=>n++;b.destroy();b.close();const d=new CloseWatcher();d.onclose=()=>n++;d.close();d.close();print(n===1);`
);
const pop = `const b=document.createElement('button');const p=document.createElement('div');p.popover='manual';document.body.append(b,p);`;
verify(
  [
    "HTMLElement.showPopover(options)",
    "HTMLElement.hidePopover()",
    "dictionary/ShowPopoverOptions",
    "dict-member/ShowPopoverOptions.source",
    "event/HTMLElement.beforetoggle",
    "event/HTMLElement.toggle"
  ],
  pop +
    `let opening=false;p.onbeforetoggle=e=>{if(e.newState==='open')opening=e.source===b && e.oldState==='closed';};p.ontoggle=e=>{if(e.newState==='open'){const visible=p.matches(':popover-open');p.hidePopover();print(opening && visible && e.source===b && !p.matches(':popover-open'));}};p.showPopover({source:b});`
);
verify(
  [
    "HTMLElement.togglePopover(options)",
    "dictionary/TogglePopoverOptions",
    "dict-member/TogglePopoverOptions.force"
  ],
  pop +
    `p.togglePopover({force:false});const hidden=!p.matches(':popover-open');p.togglePopover({force:true});p.togglePopover({force:true});print(hidden && p.matches(':popover-open'));`
);
verify(
  [
    "interface/PopoverTargetAttributes",
    "HTMLElement.popoverTargetElement",
    "HTMLElement.popoverTargetAction"
  ],
  pop +
    `b.popoverTargetElement=p;b.popoverTargetAction='show';b.click();b.click();const visible=p.matches(':popover-open');b.popoverTargetAction='hide';b.click();print(visible && !p.matches(':popover-open') && b.popoverTargetElement===p);`
);
verify(
  ["HTMLButtonElement.command", "HTMLButtonElement.commandForElement"],
  pop +
    `b.commandForElement=p;b.command='--Test';const direct=b.commandForElement===p && b.getAttribute('commandfor')==='' && b.command==='--Test';p.id='target';b.setAttribute('commandfor','other');const cleared=b.commandForElement===null;b.setAttribute('commandfor','target');b.command='SHOW-POPOVER';print(direct && cleared && b.commandForElement===p && b.command==='show-popover');`
);
verify(
  [
    "interface/GlobalEventHandlers",
    "typedef/EventHandler",
    "callback/EventHandlerNonNull"
  ],
  `const a=document.createElement('input');a.type='checkbox';a.onclick=()=>false;a.click();const blocked=!a.checked;a.onclick=null;a.click();print(blocked && a.checked);`
);
verify(
  [
    "interface/WindowEventHandlers",
    "typedef/OnErrorEventHandler",
    "callback/OnErrorEventHandlerNonNull",
    "WindowOrWorkerGlobalScope.reportError(e)"
  ],
  `const err=Error('reported');window.onerror=(message,file,line,column,error)=>{print(error===err && String(message).includes('reported') && typeof file==='string' && typeof line==='number' && typeof column==='number');return true;};window.reportError(err);`
);
verify(
  [
    "interface/VisibilityStateEntry",
    "VisibilityStateEntry.entryType",
    "VisibilityStateEntry.startTime",
    "VisibilityStateEntry.duration",
    "VisibilityStateEntry.name",
    "Document.visibilityState",
    "enum/DocumentVisibilityState",
    "Document.hidden"
  ],
  `const e=performance.getEntriesByType('visibility-state')[0];print(e.startTime===0 && e.duration===0 && e.entryType==='visibility-state' && e.name===document.visibilityState && document.hidden===(e.name==='hidden'));`
);
verify(
  [
    "Document.readyState",
    "enum/DocumentReadyState",
    "Document.currentScript",
    "Document.lastModified",
    "Document.referrer",
    "Document.hasFocus()"
  ],
  `print(document.readyState==='complete' && document.currentScript===null && document.referrer==='' && /^[0-9]{2}[/][0-9]{2}[/][0-9]{4} [0-9]{2}:[0-9]{2}:[0-9]{2}$/.test(document.lastModified) && document.hasFocus());`
);
verify(
  ["Document.cookie", "interface/NavigatorCookies", "NavigatorCookies.cookieEnabled"],
  `const key='test_cookie';document.cookie=key+'=yes;path=/';const written=document.cookie.includes(key+'=yes');document.cookie=key+'=;Max-Age=0;path=/';print(navigator.cookieEnabled && written && !document.cookie.includes(key+'='));`
);
verify(
  ["Document.designMode"],
  `document.designMode='ON';const on=document.designMode;document.designMode='off';print(on==='on' && document.designMode==='off');`
);
verify(
  ["interface/DOMStringMap"],
  `const el=document.createElement('div');el.dataset.itemId='17';const stored=el.getAttribute('data-item-id');delete el.dataset.itemId;print(stored==='17' && !el.hasAttribute('data-item-id'));`
);
verify(
  [
    "Document.applets",
    "Document.all",
    "interface/HTMLAllCollection",
    "HTMLAllCollection.length",
    "HTMLAllCollection.item(nameOrIndex)",
    "HTMLAllCollection.namedItem(name)"
  ],
  `const all=document.all;const n=all.length;const a=document.createElement('applet');a.id='legacy';document.body.append(a);print(document.applets.length===0 && all.length===n+1 && all.item(n)===a && all.namedItem('legacy')===a);`
);
verify(
  [
    "Document.open(unused1, unused2)",
    "Document.document.write(...text)",
    "Document.document.writeln(...text)",
    "Document.close()",
    "Document.clear()",
    "event/Document.readystatechange",
    "event/Document.DOMContentLoaded"
  ],
  `const frame=document.createElement('iframe');document.body.append(frame);const d=frame.contentDocument;d.open('text/html','replace');let changes='';d.addEventListener('readystatechange',()=>{changes+=d.readyState;});d.addEventListener('DOMContentLoaded',()=>{d.clear();print(changes.includes('interactive') && d.body.textContent==='AB\\nC');});d.write('<p>','A');d.writeln('B');d.write('C</p>');d.close();`
);
verify(
  ["Document.captureEvents()", "Document.releaseEvents()"],
  `let hits=0;window.document.addEventListener('click',()=>hits++);window.document.captureEvents();document.body.click();window.document.releaseEvents();document.body.click();print(hits===2);`
);
verify(
  ["DataTransferItem.getAsString(callback)", "callback/FunctionStringCallback"],
  `const d=new DataTransfer();const item=d.items.add('hello','text/plain');let sync=true;item.getAsString(text=>print(!sync && text==='hello'));sync=false;`
);
