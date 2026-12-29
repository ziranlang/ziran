import type { browserProbes } from "./browser.ts";

const child = `const frame=document.createElement('iframe');document.body.appendChild(frame);const w=frame.contentWindow!;`;
const inactive = child + `const doc=w.document;frame.remove();`;
const input = `const el=document.createElement('input');el.type='file';el.multiple=true;document.body.appendChild(el);`;
const marquee = `const el=document.createElement('marquee');el.textContent='move';document.body.appendChild(el);`;

export function documentOperations({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "Document.exitPointerLock",
    `print(document.pointerLockElement===null,document.exitPointerLock(),document.pointerLockElement===null);`
  );
  run(
    "Document.fragmentDirective",
    `const d=document.fragmentDirective;print(Object.prototype.toString.call(d),d===document.fragmentDirective,Reflect.set(document,'fragmentDirective',null));`
  );
  run(
    "Document.fullscreenEnabled",
    `const f=document.createElement('iframe');f.allow="fullscreen 'none'";document.body.appendChild(f);try{const d=f.contentDocument!;print(d.fullscreenEnabled,Reflect.set(d,'fullscreenEnabled',true),d.fullscreenEnabled);}finally{f.remove();}`
  );
  run("Document.hasStorageAccess", `print(await document.hasStorageAccess());`, true);
  run(
    "Document.requestStorageAccess",
    inactive +
      `try{await doc.requestStorageAccess();}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "DocumentOrShadowRoot.getAnimations",
    `const host=document.createElement('div');document.body.appendChild(host);const root=host.attachShadow({mode:'open'});const el=document.createElement('span');el.textContent='animate';root.appendChild(el);const a=el.animate([{opacity:0},{opacity:1}],10000);a.pause();const outside=host.animate([{opacity:1},{opacity:0}],10000);outside.pause();try{const list=root.getAnimations();print(list.includes(a),list.includes(outside));a.cancel();print(root.getAnimations().length,list.length);}finally{outside.cancel();}`
  );
  run(
    "HTMLInputElement.webkitEntries",
    input +
      `print(Array.isArray(el.webkitEntries),el.webkitEntries.length,Reflect.set(el,'webkitEntries',[]));`
  );
  for (const tag of ["input", "select"]) {
    run(
      (tag === "input" ? "HTMLInputElement" : "HTMLSelectElement") + ".showPicker",
      `const el=document.createElement('${tag}');el.disabled=true;document.body.appendChild(el);try{el.showPicker();}catch(e){print((e as Error).name);}`
    );
  }
  group("HTMLMarqueeElement", marquee, {
    loop: `el.loop=3;print(el.getAttribute('loop'));try{el.loop=0;}catch(e){print((e as Error).name,el.loop);}`,
    start: `el.stop();print(el.start(),el.start(),el.isConnected);el.stop();try{Reflect.apply(el.start,document.body,[]);}catch(e){print((e as Error).name);}`,
    stop: `el.start();print(el.stop(),el.stop(),el.textContent);try{Reflect.apply(el.stop,document.body,[]);}catch(e){print((e as Error).name);}`
  });
  run(
    "HTMLFormElement.submit",
    `const dialog=document.createElement('dialog');const form=document.createElement('form');form.method='dialog';dialog.appendChild(form);document.body.appendChild(dialog);let events=0;form.onsubmit=()=>{events++;};dialog.show();print(dialog.open);form.submit();print(dialog.open,events);`
  );
  run(
    "HTMLMediaElement.sinkId",
    `const v=document.createElement('video');print(typeof v.sinkId,v.sinkId==='',Reflect.set(v,'sinkId','missing'));`
  );
  run(
    "HTMLMediaElement.setSinkId",
    `const v=document.createElement('video');await v.setSinkId('');print(v.sinkId==='');try{await v.setSinkId('not-a-device');}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "SharedWorker",
    `const u=URL.createObjectURL(new Blob(['self.onconnect=()=>{}'],{type:'text/javascript'}));try{const worker=new window.SharedWorker(u);worker.port.close();print(worker instanceof window.SharedWorker);}catch(e){print((e as Error).name);}finally{URL.revokeObjectURL(u);}`
  );
  run(
    "Navigator.getGamepads",
    `const pads=window.navigator.getGamepads();print(Array.isArray(pads),pads.every(g=>g===null||g instanceof window.Gamepad));`
  );
  run(
    "WindowOrWorkerGlobalScope.indexedDB",
    `const db=window.indexedDB;print(db instanceof window.IDBFactory,db.cmp('b','a'));try{db.open('probe');}catch(e){print((e as Error).name);}`
  );
}
