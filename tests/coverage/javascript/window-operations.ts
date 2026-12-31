import type { browserProbes } from "./browser.ts";
// Window operations target a sandboxed child in the headless test page. The child
// cannot open dialogs or auxiliary windows and has no top-level navigation access.
const child = `const f=document.createElement('iframe');f.setAttribute('sandbox','allow-same-origin');document.body.appendChild(f);const w=f.contentWindow!;try{`;
const finish = `}finally{f.remove();}`;

export function windowOperations({ run }: ReturnType<typeof browserProbes>) {
  for (const [key, args] of Object.entries({
    alert: `['probe']`,
    confirm: `['probe']`,
    prompt: `['probe','value']`,
    print: "[]",
    close: "[]",
    focus: "[]",
    blur: "[]",
    moveBy: "[3,4]",
    moveTo: "[8,12]",
    resizeBy: "[4,3]",
    resizeTo: "[100,120]"
  })) {
    const observe =
      key === "close"
        ? `print(w.closed,f.isConnected);`
        : key === "focus" || key === "blur"
          ? `print(document.activeElement===f);`
          : `print(w.innerWidth===width,w.innerHeight===height);`;
    const before = key === "blur" ? `w.focus();` : "";
    run(
      key,
      child +
        before +
        `const width=w.innerWidth,height=w.innerHeight;const method=globalThis.${key};print(Reflect.apply(method,w,${args}));` +
        observe +
        finish
    );
    if (!["alert", "confirm", "prompt"].includes(key)) {
      run(
        "Window." + key,
        child +
          before +
          `const width=w.innerWidth,height=w.innerHeight;print(w.${key}(${args.slice(1, -1)}));` +
          observe +
          finish
      );
    }
  }
  run(
    "Window.open",
    child +
      `const self=w.open('','_self');print(self===w,self!.document===w.document);` +
      finish
  );
  run(
    "external",
    `const x=globalThis.external;print(Object.prototype.toString.call(x),x===window.external);`
  );
  run(
    "indexedDB",
    `const db=globalThis.indexedDB;print(db===window.indexedDB,db.cmp([2,3],[2,4]));`
  );
  run(
    "localStorage",
    `for(const key of ['localStorage','sessionStorage']){
       const d=Object.getOwnPropertyDescriptor(window,key)!;
       print(Object.keys(window).includes(key),typeof d.get,d.set===undefined,d.enumerable,d.configurable);
       try{print(Reflect.apply(d.get!,window,[]));}catch(e){print((e as Error).name);}
     }
     try{print(globalThis.localStorage.length);}catch(e){print((e as Error).name);}`
  );
  run(
    "toString",
    `const method=globalThis.toString;print(method.call(window),method.call([1,2]),method.call(null));`
  );
  run(
    "webkitURL",
    `const u=new globalThis.webkitURL('/ziran','https://git.waozi.xyz/');print(u.pathname,u instanceof window.URL,globalThis.webkitURL===window.URL);`
  );
  run(
    "Navigator.sendBeacon",
    `try{window.navigator.sendBeacon('about:blank','probe');}catch(e){print((e as Error).name);}`
  );
  run(
    "Navigator.vibrate",
    child +
      `const n=w.navigator;print(n.userActivation.hasBeenActive,n.vibrate(0));` +
      finish
  );
  run(
    "ScreenOrientation.lock",
    child +
      `try{await w.screen.orientation.lock('portrait');}catch(e){print((e as Error).name);}` +
      finish,
    true
  );
  run(
    "ScreenOrientation.unlock",
    child +
      `const o=w.screen.orientation;const before=o.type;print(o.unlock(),o.type===before);` +
      finish
  );
  run(
    "Element.requestPointerLock",
    `const detached=document.createElement('div');try{await detached.requestPointerLock();}catch(e){print(document.pointerLockElement===null,(e as Error).name);}`,
    true
  );
  run(
    "PointerLockOptions.unadjustedMovement",
    `const detached=document.createElement('div');let read=false;try{await detached.requestPointerLock({get unadjustedMovement(){read=true;return true;}});}catch(e){print(read,(e as Error).name);}`,
    true
  );
  run(
    "FullscreenOptions.navigationUI",
    `const detached=document.createElement('div');let read=false;try{await detached.requestFullscreen({get navigationUI(){read=true;return 'hide' as const;}});}catch(e){print(read,(e as Error).name);}`,
    true
  );
}
