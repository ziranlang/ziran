import type { browserProbes } from "./browser.ts";
// Keep this in the denied iframe. Never request permission or show a system notification.
const denied = `if(window.Notification.permission!=='denied')throw Error('expected denied notifications');`;
const setup =
  denied +
  `const n=new window.Notification('probe',{body:'message',dir:'rtl',lang:'es',tag:'group',data:{value:7},silent:true,requireInteraction:true,icon:'data:,icon'});`;

export function notificationEvents({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "Notification",
    setup + `print(n instanceof window.Notification,Object.prototype.toString.call(n));`
  );
  run(
    "Notification.permission",
    `print(window.Notification.permission,Reflect.set(window.Notification,'permission','granted'),window.Notification.permission);`
  );
  group("Notification", setup, {
    prototype: `print(Object.getPrototypeOf(n)===window.Notification.prototype,n.constructor===window.Notification);`,
    title: `print(n.title,Reflect.set(n,'title','changed'),n.title);`,
    close: `print(n.close(),n.close(),n.title);`,
    addEventListener: `let calls=0;n.addEventListener('click',()=>calls++,{once:true});n.dispatchEvent(new Event('click'));n.dispatchEvent(new Event('click'));print(calls);`,
    removeEventListener: `let calls=0;const f=()=>calls++;n.addEventListener('click',f);n.dispatchEvent(new Event('click'));n.removeEventListener('click',f);n.dispatchEvent(new Event('click'));print(calls);`
  });
  for (const key of [
    "body",
    "lang",
    "tag",
    "silent",
    "dir",
    "requireInteraction",
    "icon",
    "data"
  ]) {
    const prop = key === "data" ? "n.data.value" : "n." + key;
    run(
      "Notification." + key,
      setup + `print(${prop},Reflect.set(n,'${key}',null),${prop});`
    );
  }
  for (const [key, value] of Object.entries({
    body: "'second'",
    tag: "'id'",
    lang: "'de'",
    dir: "'ltr'",
    requireInteraction: "true",
    silent: "true",
    icon: "'data:,sample'",
    badge: "'data:,badge'",
    data: "{value:19}"
  })) {
    run(
      "NotificationOptions." + key,
      denied +
        `let read=false;const n=new window.Notification('options',{get ${key}(){read=true;return ${value} as const;}});print(read,${key === "data" ? "n.data.value" : key === "badge" ? "Reflect.get(n,'badge')" : "n." + key});`
    );
  }
  for (const type of ["click", "error", "close", "show"]) {
    run(
      "Notification.on" + type,
      setup +
        `let count=0;n.on${type}=e=>{if(e.target===n)count++;};n.dispatchEvent(new Event('${type}'));n.on${type}=null;n.dispatchEvent(new Event('${type}'));print(count,n.on${type});`
    );
    // The denied notification also queues a real error. Observe both dispatches
    // before the browser oracle removes its iframe or the ZX host drains tasks.
    if (type === "error") {
      run(
        "NotificationEventMap.error",
        setup +
          `await new Promise<void>((resolve,reject)=>{const timer=window.setTimeout(()=>reject(Error('Missing notification error')),5000);n.addEventListener('error',e=>{print(e.type,e.currentTarget===n,e instanceof Event,e.isTrusted);if(e.isTrusted){window.clearTimeout(timer);resolve();}});n.dispatchEvent(new Event('error'));});`,
        true
      );
      continue;
    }
    run(
      "NotificationEventMap." + type,
      setup +
        `n.addEventListener('${type}',e=>print(e.type,e.currentTarget===n,e instanceof Event));n.dispatchEvent(new Event('${type}'));`
    );
  }
}
