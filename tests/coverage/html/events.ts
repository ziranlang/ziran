import { api, programs } from "./api.ts";
import { handlerPrograms } from "./handlers.ts";

programs.push(...handlerPrograms());

const interaction = api("interaction");
interaction.element(
  "activation",
  "<input type=checkbox>",
  "el.checked",
  true,
  "el.click();"
);
interaction.element(
  "autocapitalization",
  "<input type=text autocapitalize=on>",
  "el.autocapitalize",
  "sentences"
);
interaction.element(
  "autocorrection",
  "<form autocorrect=off><input></form>",
  "el.firstChild.autocorrect",
  false
);
interaction.element(
  "writing-suggestions",
  "<div writingsuggestions=false><span></span></div>",
  "el.firstChild.writingSuggestions",
  "false"
);
interaction.element(
  "spelling-and-grammar-checking",
  "<div spellcheck=false><textarea></textarea></div>",
  "el.firstChild.spellcheck",
  false
);
interaction.element(
  "focus focus-management-apis introduction-8",
  "<button>Focus</button>",
  "document.activeElement===el",
  true,
  "el.focus({preventScroll:true});"
);
interaction.element(
  "focus-processing-model data-model",
  "<input><button></button>",
  "events",
  "blur-focus",
  "let events='';el.focus();el.onblur=()=>events+='blur';host.lastChild.onfocus=()=>events+='-focus';host.lastChild.focus();"
);
interaction.element(
  "inert-subtrees",
  "<div inert><button></button></div>",
  "document.activeElement===el.firstChild",
  false,
  "el.firstChild.focus();"
);
interaction.element(
  "sequential-focus-navigation",
  "<button tabindex=-1></button>",
  "el.tabIndex===-1 && document.activeElement===el",
  true,
  "el.focus();"
);
interaction.element(
  "modal-dialogs-and-inert-subtrees",
  "<dialog></dialog><button></button>",
  "document.activeElement===host.lastChild",
  false,
  "el.showModal();host.lastChild.focus();"
);
interaction.element(
  "assigning-keyboard-shortcuts keyboard-shortcuts-processing-model introduction-9",
  "<button accesskey='invalid'></button>",
  "el.accessKeyLabel",
  ""
);
interaction.element(
  "editing editing-2 best-practices-for-in-page-editors",
  "<div contenteditable><b>text</b></div>",
  "el.firstChild.isContentEditable",
  true
);
interaction.element(
  "editing-apis interaction-with-selection",
  "<textarea>abc</textarea>",
  "el.value",
  "aZc",
  "el.setSelectionRange(1,2);el.setRangeText('Z');"
);
interaction.check(
  "making-entire-documents-editable:-the-designmode-idl-attribute",
  "doc.designMode",
  "on",
  "const doc=document.implementation.createHTMLDocument('');doc.designMode='ON';"
);
interaction.element(
  "find-in-page interaction-with-details-and-hidden=until-found",
  "<details><summary>summary</summary>needle-23567</details>",
  "el.open",
  true,
  "window.find('needle-23567');"
);
interaction.check(
  "close-requests close-requests-and-close-watchers the-closewatcher-interface",
  "closed",
  1,
  "let closed=0;const watcher=new CloseWatcher();watcher.onclose=()=>closed++;watcher.requestClose();"
);
interaction.check(
  "close-watcher-infrastructure",
  "closed",
  false,
  "let closed=false;const watcher=new CloseWatcher();watcher.onclose=()=>closed=true;watcher.destroy();watcher.close();"
);
interaction.check(
  "the-toggleevent-interface",
  "new ToggleEvent('toggle',{oldState:'closed',newState:'open'}).newState",
  "open"
);
interaction.check(
  "the-commandevent-interface",
  "new CommandEvent('command',{command:'--save'}).command",
  "--save"
);
interaction.check(
  "page-visibility",
  "document.hidden===(document.visibilityState==='hidden')",
  true
);
interaction.check(
  "the-visibilitystateentry-interface",
  "performance.getEntriesByType('visibility-state')[0].startTime",
  0
);
interaction.check(
  "the-useractivation-interface user-activation-data-model tracking-user-activation",
  "navigator.userActivation.hasBeenActive",
  false
);
interaction.element(
  "user-activation-processing-model",
  "<button></button>",
  "navigator.userActivation.isActive",
  false,
  "el.click();"
);
interaction.script(
  "user-activation-gated-apis",
  "document.body.requestFullscreen().then(()=>print('opened'),e=>print(e.name));",
  "TypeError"
);
const interactive = api("interactive-elements");
interactive.script(
  "interactive-elements the-details-element the-summary-element",
  `document.body.innerHTML = '<details id=a name=n open><summary>A</summary></details><details id=b name=n open></details>';
  const [a, b] = document.querySelectorAll("details");
  let told = "";
  for (const d of [a, b]) d.ontoggle = (e) => told += d.id + e.oldState + e.newState + d.open + " ";
  setTimeout(() => {
    b.open = true;
    setTimeout(() => { a.querySelector("summary").click(); setTimeout(() => print(told.trim()), 0); }, 0);
  }, 0);`,
  "aclosedopentrue bclosedclosedfalse bclosedopentrue aopenclosedfalse aclosedopentrue bopenclosedfalse"
);
interactive.element(
  "dialog-light-dismiss",
  "<div><dialog></dialog><dialog closedby=wrong></dialog><dialog closedby=NONE></dialog><dialog closedby=closerequest></dialog><dialog closedby=any></dialog></div>",
  "told",
  "none none none closerequest any|closerequest closerequest none closerequest any",
  "const all=[...el.children],by=()=>all.map(d=>d.closedBy).join(' ');all.forEach(d=>d.show());let told=by();all.forEach(d=>{d.close();d.showModal();});told+='|'+by();"
);
// What a dialog returns, and what an opening one focuses, modal and not.
interactive.element(
  "the-dialog-element",
  "<div><button id=out>0</button><dialog id=d></dialog></div>",
  "told.join()",
  "a out a,a out a,b out b,b out b,d out d,false yes",
  `const d = el.lastChild, told = [], at = () => document.activeElement?.id || "body";
    for (const markup of [
      "<button id=a>1</button><button id=b>2</button>",
      "<button id=a>1</button><input id=b>",
      "<button id=a>1</button><button id=b autofocus>2</button>",
      "<button disabled>1</button><p tabindex=-1 id=a>2</p><input id=b>",
      "<p>Text</p>"
    ]) {
      d.innerHTML = markup;
      el.firstChild.focus();
      d.showModal();
      let line = at();
      d.close();
      line += " " + at();
      d.show();
      told.push(line + " " + at());
      d.close();
    }
    d.showModal();
    d.close("yes");
    told.push(d.open + " " + d.returnValue);`
);
interactive.element(
  "using-the-button-element-to-define-a-command commands facets-2",
  "<button disabled>Save</button>",
  "called",
  false,
  "let called=false;el.onclick=()=>called=true;el.click();"
);
interactive.element(
  "using-the-input-element-to-define-a-command",
  "<input type=reset form=target><form id=target><input value=A></form>",
  "el.form.elements[1].value",
  "A",
  "el.form.elements[1].value='B';el.click();"
);
interactive.element(
  "using-the-option-element-to-define-a-command",
  "<select><option>A<option selected>B</select>",
  "el.selectedOptions[0].label",
  "B"
);
interactive.element(
  "using-the-a-element-to-define-a-command",
  "<a href=#next>Next</a>",
  "action",
  "#next",
  "let action='';el.onclick=e=>{e.preventDefault();action=el.hash;};el.click();"
);
interactive.element(
  "using-the-accesskey-attribute-on-a-legend-element-to-define-a-command",
  "<fieldset><legend accesskey=k>K</legend><input></fieldset>",
  "el.firstChild.accessKey",
  "k"
);
interactive.element(
  "using-the-accesskey-attribute-to-define-a-command-on-other-elements",
  "<span accesskey=x tabindex=0></span>",
  "el.accessKey",
  "x"
);
api("popover").element(
  "popover-light-dismiss",
  "<div popover></div><div popover></div>",
  "el.matches(':popover-open')",
  false,
  "el.showPopover();host.lastChild.showPopover();"
);
const dnd = api("dnd");
const transfer = "const data=new DataTransfer();data.setData('text/plain','before');";
dnd.check(
  "dnd the-datatransfer-interface the-drag-data-store",
  "data.getData('text/plain')",
  "after",
  transfer + "data.setData('text','after');"
);
dnd.check("the-datatransferitem-interface", "data.items[0].kind", "string", transfer);
dnd.check(
  "the-datatransferitemlist-interface",
  "data.items.length",
  0,
  transfer + "data.items.remove(0);"
);
dnd.check(
  "the-dragevent-interface event-drag",
  "new DragEvent('drag',{dataTransfer:data}).dataTransfer===data",
  true,
  transfer
);
dnd.check(
  "security-risks-in-the-drag-and-drop-model",
  "new DragEvent('drop').dataTransfer===null",
  true
);
dnd.element(
  "dndevents drag-and-drop-processing-model",
  "<div></div>",
  "el.dispatchEvent(new DragEvent('dragover',{cancelable:true}))",
  false,
  "el.ondragover=e=>e.preventDefault();"
);
const clones = api("structured-data");
clones.check(
  "safe-passing-of-structured-data structured-cloning structuredserialize structureddeserialize",
  "copy!==obj && copy.self===copy",
  true,
  "const obj={self:{}};obj.self=obj;const copy=structuredClone(obj);"
);
clones.check(
  "serializable-objects structuredserializeinternal",
  "structuredClone(new Map([['x',5]])).get('x')",
  5
);
clones.check(
  "transferable-objects structuredserializewithtransfer structureddeserializewithtransfer",
  "buffer.byteLength===0 && copy.byteLength===8",
  true,
  "const buffer=new ArrayBuffer(8);const copy=structuredClone(buffer,{transfer:[buffer]});"
);
clones.check(
  "performing-structured-clones-from-other-specifications structuredserializeforstorage",
  "history.state.key",
  "old",
  "const state={key:'old'};history.replaceState(state,'');state.key='new';"
);
clones.script(
  "restricting-to-the-same-agent-cluster",
  "try {history.replaceState(new WebAssembly.Memory({initial:1,maximum:1,shared:true}).buffer,'');print('stored');} catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "DataCloneError"
);
api("comms").check(
  "comms the-messageevent-interface",
  "new MessageEvent('message',{data:'abc',lastEventId:'9'}).lastEventId",
  9
);
const messages = api("web-messaging");
messages.script(
  "web-messaging introduction-13 posting-messages the-messageeventtarget-mixin",
  "window.onmessage=e=>print(e.data);window.postMessage('hello','*');",
  "hello"
);
messages.script(
  "authors security-postmsg user-agents",
  "window.onmessage=e=>print(e.source===window && e.origin===location.origin);window.postMessage(3,location.origin);",
  true
);
messages.script(
  "channel-messaging introduction-14 message-channels message-ports",
  "const c=new MessageChannel();c.port1.onmessage=e=>print(e.data.n);const v={n:7};c.port2.postMessage(v);v.n=0;",
  7
);
messages.script(
  "ports-as-the-basis-of-abstracting-out-service-implementations examples-5",
  "const c=new MessageChannel();c.port1.onmessage=e=>c.port1.postMessage(e.data+1);c.port2.onmessage=e=>print(e.data);c.port2.postMessage(41);",
  42
);
messages.script(
  "ports-as-the-basis-of-an-object-capability-model-on-the-web ports-and-garbage-collection",
  "const c=new MessageChannel();const grant=new MessageChannel();grant.port2.onmessage=e=>print(e.data);c.port1.onmessage=e=>e.ports[0].postMessage('granted');c.port2.postMessage(null,[grant.port1]);",
  "granted"
);
messages.script(
  "broadcasting-to-many-ports broadcasting-to-other-browsing-contexts",
  "const a=new BroadcastChannel('test');const b=new BroadcastChannel('test');b.onmessage=e=>{print(e.data);a.close();b.close();};a.postMessage(8);",
  8
);
const storage = api("webstorage");
for (const [name, anchors] of [
  ["localStorage", "the-localstorage-attribute webstorage introduction-16"],
  ["sessionStorage", "the-sessionstorage-attribute storage"]
]) {
  storage.check(
    anchors,
    "value",
    "42",
    `const store=${name};store.setItem('html-key',42);const value=store.getItem('html-key');store.removeItem('html-key');`
  );
}
storage.check(
  "the-storage-interface",
  "sessionStorage.getItem('html-key')===null",
  true,
  "sessionStorage.setItem('html-key',1);sessionStorage.removeItem('html-key');"
);
storage.check(
  "the-storageevent-interface",
  "new StorageEvent('storage',{key:'k',oldValue:'a',newValue:'b'}).oldValue",
  "a"
);
storage.check(
  "privacy user-tracking sensitivity-of-data",
  "localStorage.getItem('html-key')===null",
  true,
  "localStorage.setItem('html-key','sensitive');localStorage.removeItem('html-key');"
);
storage.script(
  "security-storage implementation-risks",
  `const f=document.createElement('iframe');f.sandbox='allow-scripts';f.srcdoc='<script>try{localStorage.getItem("k")}catch(e){parent.postMessage(e.name,"*")}</script>';window.onmessage=e=>print(e.data);document.body.append(f);`,
  "SecurityError"
);
const timer = api("timers-and-user-prompts");
timer.script(
  "timers",
  "let n=0;const id=setTimeout(()=>n++,0);clearTimeout(id);setTimeout(()=>print(n),5);",
  0
);
timer.script(
  "microtask-queuing",
  "let s='A';queueMicrotask(()=>print(s));s+='B';",
  "AB"
);
timer.script(
  "simple-dialogs user-prompts",
  "const f=document.createElement('iframe');f.sandbox='allow-same-origin';document.body.append(f);print(f.contentWindow?.confirm('test'));",
  false
);
timer.check("printing", "typeof window.print", "function");
const system = api("system-state");
system.check(
  "system-state-and-capabilities the-navigator-object client-identification",
  "navigator.userAgent.length>0",
  true
);
system.check(
  "language-preferences",
  "navigator.languages[0]===navigator.language",
  true
);
system.check("navigator.online", "typeof navigator.onLine", "boolean");
system.check(
  "pdf-viewing-support",
  "navigator.pdfViewerEnabled===(navigator.mimeTypes.namedItem('application/pdf')!==null)",
  true
);
system.check("user-agent-automation", "typeof navigator.webdriver", "boolean");
system.script(
  "custom-handlers security-and-privacy",
  "try{navigator.registerProtocolHandler('bad-scheme','/test?q=%s');print('accepted');}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "SecurityError"
);
system.check(
  "cookies",
  "found",
  true,
  "document.cookie='coverage=one; SameSite=Strict';const found=document.cookie.includes('coverage=one');document.cookie='coverage=; Max-Age=0';"
);
const sse = api("server-sent-events");

function stream(anchors: string, text: string, result: string, expected: string) {
  sse.script(
    anchors,
    `const events=new EventSource('data:text/event-stream,${encodeURIComponent(text)}');events.onmessage=e=>{events.close();print(${result});};`,
    expected
  );
}

stream(
  "server-sent-events server-sent-events-intro sse-processing-model",
  "data: Hello\n\n",
  "e.data",
  "Hello"
);
stream(
  "parsing-an-event-stream event-stream-interpretation authoring-notes",
  ":ignore\r\ndata: A\r\ndata:B\r\n\r\n",
  "e.data",
  "A\nB"
);
stream(
  "the-eventsource-interface garbage-collection implementation-advice",
  "data:x\n\n",
  "events.readyState===EventSource.CLOSED",
  "true"
);
stream("the-last-event-id-header", "id: 17\ndata:a\n\n", "e.lastEventId", "17");
const workers = api("workers");

function worker(
  anchors: string,
  code: string,
  expected: string | number | boolean,
  type = "classic"
) {
  workers.script(
    anchors,
    `const url=URL.createObjectURL(new Blob([${JSON.stringify(code)}],{type:'text/javascript'}));
const task=new Worker(url,{type:'${type}'});task.onmessage=e=>{print(e.data);task.terminate();URL.revokeObjectURL(url);};task.postMessage(6);`,
    expected
  );
}

worker(
  "workers introduction-15 creating-workers creating-a-dedicated-worker dedicated-workers-and-the-worker-interface",
  "postMessage(21*2);",
  42
);
worker(
  "communicating-with-a-dedicated-worker dedicated-workers-and-the-dedicatedworkerglobalscope-interface worker-processing-model",
  "onmessage=e=>postMessage(e.data+1);",
  7
);
worker(
  "the-global-scope the-workerglobalscope-common-interface scope-2",
  "postMessage(self===globalThis && typeof document==='undefined');",
  true
);
worker(
  "a-background-number-crunching-worker tutorials examples-6",
  "onmessage=e=>{let n=1;for(let i=1;i<=e.data;i++)n*=i;postMessage(n);};",
  720
);
worker(
  "apis-available-to-workers the-workernavigator-object navigator.hardwareconcurrency",
  "postMessage(navigator.hardwareConcurrency>=1);",
  true
);
worker(
  "script-settings-for-workers worker-locations infrastructure-2",
  "postMessage(self.location.protocol);",
  "blob:"
);
worker(
  "module-worker-example",
  "postMessage(import.meta.url.startsWith('blob:'));",
  true,
  "module"
);
worker(
  "worker-event-loop the-worker's-lifetime",
  "let n=0;queueMicrotask(()=>n++);setTimeout(()=>{postMessage(n);close();},0);",
  1
);
worker(
  "importing-scripts-and-libraries providing-libraries",
  "importScripts('data:text/javascript,self.answer%3D42');postMessage(self.answer);",
  42
);
worker(
  "delegation",
  `const url=URL.createObjectURL(new Blob(['postMessage(12)'],{type:'text/javascript'}));const sub=new Worker(url);sub.onmessage=e=>postMessage(e.data);`,
  12
);
workers.script(
  "the-abstractworker-mixin runtime-script-errors-2",
  `const w=new Worker(URL.createObjectURL(new Blob(['throw Error("worker");'],{type:'text/javascript'})));w.onerror=e=>{e.preventDefault();print(e.type);w.terminate();};`,
  "error"
);
workers.script(
  "shared-workers shared-workers-introduction shared-workers-and-the-sharedworker-interface",
  `const w=new SharedWorker(URL.createObjectURL(new Blob(['onconnect=e=>e.ports[0].postMessage("ready")'],{type:'text/javascript'})));w.port.onmessage=e=>{print(e.data);w.port.close();};`,
  "ready"
);
workers.script(
  "shared-workers-and-the-sharedworkerglobalscope-interface shared-state-using-a-shared-worker",
  `const url=URL.createObjectURL(new Blob(['let n=0;onconnect=e=>e.ports[0].postMessage(++n)'],{type:'text/javascript'}));let sum=0;for(let i=0;i<2;i++){const w=new SharedWorker(url);w.port.onmessage=e=>{sum+=e.data;if(sum>=3)print(sum);w.port.close();};}`,
  3
);
const worklets = api("worklets");
const audio = `const ctx=new OfflineAudioContext(1,128,44100);const worklet=ctx.audioWorklet;`;
const processor = `class Tone extends AudioWorkletProcessor {process(inputs,outputs){outputs[0][0].fill(0.25);return true;}}registerProcessor('tone',Tone);`;
const moduleUrl = `const url=URL.createObjectURL(new Blob([${JSON.stringify(processor)}],{type:'text/javascript'}));`;
worklets.script(
  "worklets worklets-intro worklets-worklet worklets-examples-loading",
  audio +
    moduleUrl +
    `worklet.addModule(url).then(()=>print(new AudioWorkletNode(ctx,'tone').numberOfOutputs));`,
  1
);
worklets.script(
  "worklets-idempotent worklets-lifetime worklets-infrastructure",
  audio +
    moduleUrl +
    `worklet.addModule(url).then(()=>worklet.addModule(url)).then(()=>print(new AudioWorkletNode(ctx,'tone').numberOfInputs));`,
  1
);
worklets.script(
  "worklets-global worklets-example-registering worklets-examples worklets-motivations",
  audio +
    moduleUrl +
    `worklet.addModule(url).then(()=>{new AudioWorkletNode(ctx,'tone').connect(ctx.destination);return ctx.startRendering();}).then(b=>print(b.getChannelData(0)[64]));`,
  0.25
);
worklets.script(
  "worklets-creation-termination worklet-agents-and-event-loops script-settings-for-worklets",
  audio +
    `const source='class Info extends AudioWorkletProcessor {constructor(){super();this.port.postMessage(sampleRate);}process(){return false;}}registerProcessor("info",Info);';worklet.addModule(URL.createObjectURL(new Blob([source],{type:'text/javascript'}))).then(()=>{const n=new AudioWorkletNode(ctx,'info');n.port.onmessage=e=>print(e.data);n.connect(ctx.destination);ctx.startRendering();});`,
  44100
);
