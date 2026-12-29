import type { secureBrowser } from "./secure-browser.ts";

const wake = `const wake=window.navigator.wakeLock;`;
const held = wake + `const token=await wake.request('screen');try{`;
const release = `}finally{await token.release();}`;
const clip = `const api=window.navigator.clipboard;`;
const item = `const blob=new window.Blob(['entry'],{type:'text/plain'});const item=new window.ClipboardItem({'text/plain':blob,'text/html':Promise.resolve('<b>entry</b>')});`;

export function securePlatform({ group, run }: ReturnType<typeof secureBrowser>) {
  run(
    "Navigator.wakeLock",
    wake + `print(wake===window.navigator.wakeLock,wake instanceof window.WakeLock);`
  );
  group("WakeLock", wake, {
    "": `print(wake instanceof window.WakeLock,typeof wake.request);`,
    prototype: `print(Object.getPrototypeOf(wake)===window.WakeLock.prototype,wake.constructor===window.WakeLock);`
  });
  run("WakeLock.request", held + `print(token.type,token.released);` + release);
  const released = `const done=new Promise<Event>(resolve=>token.addEventListener('release',resolve,{once:true}));await token.release();const event=await done;`;
  group(
    "WakeLockSentinel",
    held,
    {
      "": `print(token instanceof window.WakeLockSentinel,token instanceof window.EventTarget);`,
      prototype: `print(Object.getPrototypeOf(token)===window.WakeLockSentinel.prototype,token.constructor===window.WakeLockSentinel);`,
      type: `print(token.type);await token.release();print(token.type);`,
      released: `print(token.released);await token.release();print(token.released);`,
      release: `let calls=0;token.addEventListener('release',()=>calls++);await token.release();await token.release();print(calls,token.released);`,
      addEventListener:
        released + `print(event.target===token,event.type,token.released);`,
      removeEventListener:
        `let calls=0;const listener=()=>calls++;token.addEventListener('release',listener);token.removeEventListener('release',listener);` +
        released +
        `print(event.type,calls);`,
      onrelease: `const message=new Promise<Event>(resolve=>{token.onrelease=resolve;});await token.release();const e=await message;print(e.type,e.target===token);`
    },
    release
  );
  run(
    "WakeLockSentinelEventMap.release",
    held +
      released +
      `const e:WakeLockSentinelEventMap['release']=event;print(e.type,e.isTrusted,e.target===token);` +
      release
  );
  // ClipboardItem supports local MIME conversion without accessing clipboard contents.
  run(
    "Navigator.clipboard",
    clip + `print(api===window.navigator.clipboard,api instanceof window.Clipboard);`
  );
  group("Clipboard", clip, {
    "": `print(api instanceof window.Clipboard,api instanceof window.EventTarget);`,
    prototype: `print(Object.getPrototypeOf(api)===window.Clipboard.prototype,api.constructor===window.Clipboard);`
  });
  group("ClipboardItem", item, {
    "": `print(item instanceof window.ClipboardItem,item.types.length);`,
    prototype: `print(Object.getPrototypeOf(item)===window.ClipboardItem.prototype,item.constructor===window.ClipboardItem);`,
    types: `print(item.types.join(','),Object.isFrozen(item.types));`,
    getType: `const html=await item.getType('text/html');print(html.type,await html.text(),await (await item.getType('text/plain')).text());try{await item.getType('image/png');}catch(e){print((e as Error).name);}`
  });
  run(
    "ClipboardItem.supports",
    `print(window.ClipboardItem.supports('text/plain'),window.ClipboardItem.supports('image/png'),window.ClipboardItem.supports('invalid'));`
  );
  // Chromium takes one initialization dictionary. The pinned DOM declaration takes a message first.
  const transport = `const error=Reflect.construct(window.WebTransportError,[{streamErrorCode:37}]);`;
  group("WebTransportError", transport, {
    "": `print(error instanceof window.WebTransportError,error.name);`,
    prototype: `print(Object.getPrototypeOf(error)===window.WebTransportError.prototype,error instanceof window.DOMException);`,
    source: `print(error.source,new window.WebTransportError().source);`,
    streamErrorCode: `print(error.streamErrorCode,new window.WebTransportError().streamErrorCode);`
  });
  group("WebTransportErrorOptions", "", {
    streamErrorCode: `const error=Reflect.construct(window.WebTransportError,[{streamErrorCode:255}]);print(error.source,error.streamErrorCode);`
  });
}
