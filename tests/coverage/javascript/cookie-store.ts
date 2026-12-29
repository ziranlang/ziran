import type { secureBrowser } from "./secure-browser.ts";

const start = `const s=window.cookieStore;const key='probe';try{`;
const saved = start + `await s.set(key,'pear');`;
const end = `}finally{await s.delete(key);}`;
const event = `const change=()=>new Promise<CookieChangeEvent>(resolve=>s.addEventListener('change',resolve,{once:true}));const next=change();await s.set(key,'pear');const added=await next;`;
const removal =
  event + `const pending=change();await s.delete(key);const removed=await pending;`;

export function cookieStore({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "Window.cookieStore",
    saved +
      `print(s===window.cookieStore,window.document.cookie.includes('probe=pear'));` +
      end
  );
  group(
    "CookieStore",
    start,
    {
      "": `print(s instanceof window.CookieStore,await s.get(key)===null);`,
      prototype: `print(Object.getPrototypeOf(s)===window.CookieStore.prototype,s.constructor===window.CookieStore);`,
      get: `print(await s.get(key)===null);await s.set(key,'pear');print((await s.get(key))!.value);`,
      set: `await s.set(key,'pear');await s.set(key,'apple');print((await s.get(key))!.value,(await s.getAll(key)).length);`,
      getAll: `print((await s.getAll()).length);await s.set(key,'pear');print((await s.getAll()).map(item=>item.name).join(','));`,
      delete: `await s.set(key,'pear');print((await s.get(key))!.value);await s.delete(key);print(await s.get(key)===null);`,
      addEventListener: event + `print(added.target===s,added.changed[0].name);`,
      removeEventListener:
        `let calls=0;const listener=()=>calls++;s.addEventListener('change',listener);s.removeEventListener('change',listener);` +
        event +
        `print(added.type,calls);`,
      onchange: `const changed=new Promise<CookieChangeEvent>(resolve=>{s.onchange=resolve;});await s.set(key,'pear');const e=await changed;s.onchange=null;print(e.changed[0].value,s.onchange===null);`
    },
    end
  );
  run(
    "CookieStoreEventMap.change",
    start +
      removal +
      `print(added.type,removed.type,added.isTrusted,removed.isTrusted);` +
      end
  );
  group(
    "CookieChangeEvent",
    start + removal,
    {
      "": `print(added instanceof window.CookieChangeEvent,removed instanceof window.Event);`,
      prototype: `print(Object.getPrototypeOf(added)===window.CookieChangeEvent.prototype,removed.constructor===window.CookieChangeEvent);`,
      changed: `print(added.changed.length,added.changed[0].value,removed.changed.length);`,
      deleted: `print(added.deleted.length,removed.deleted.length,removed.deleted[0].name);`
    },
    end
  );
  group(
    "CookieChangeEventInit",
    start + removal,
    {
      changed: `const e=new window.CookieChangeEvent('change',{changed:[...added.changed]});print(e.changed[0].value,e.deleted.length);`,
      deleted: `const e=new window.CookieChangeEvent('change',{deleted:[...removed.deleted]});print(e.deleted[0].name,e.changed.length);`
    },
    end
  );
  group(
    "CookieListItem",
    saved + `const [item]=await s.getAll(key);`,
    {
      name: `print(item.name,item.name===key);`,
      value: `print(item.value,item.value==='pear');`
    },
    end
  );
  group(
    "CookieInit",
    start + `const data={name:key,value:'pear'};`,
    {
      name: `await s.set(data);print((await s.get(key))!.name);`,
      value: `await s.set({...data,value:'apple'});print((await s.get(key))!.value);`,
      domain: `await s.set({...data,domain:null});print(Reflect.get((await s.get(key))!,'domain'));`,
      expires: `await s.set(data);await s.set({...data,expires:1});print(await s.get(key)===null);`,
      partitioned: `try{await s.set({...data,partitioned:true});print(Reflect.get((await s.get(key))!,'partitioned'));}finally{await s.delete({name:key,partitioned:true});}`,
      path: `await s.set({...data,path:'/'});print(Reflect.get((await s.get(key))!,'path'));`,
      sameSite: `await s.set({...data,sameSite:'lax'});print(Reflect.get((await s.get(key))!,'sameSite'));`
    },
    end
  );
  group(
    "CookieStoreGetOptions",
    saved,
    {
      name: `print(await s.get({name:'other'})===null,(await s.get({name:key}))!.value);`,
      url: `print((await s.getAll({url:window.origin+'/'})).length);`
    },
    end
  );
  group(
    "CookieStoreDeleteOptions",
    saved,
    {
      name: `await s.delete({name:'other'});print((await s.get(key))!.name);await s.delete({name:key});print(await s.get(key)===null);`,
      path: `await s.delete({name:key,path:'/other'});print(Reflect.get((await s.get(key))!,'path'));await s.delete({name:key,path:'/'});print(await s.get(key)===null);`,
      domain: `await s.delete({name:key,domain:null});print(await s.get(key)===null);`,
      partitioned: `await s.delete({name:key,partitioned:true});print(Reflect.get((await s.get(key))!,'partitioned'));await s.delete({name:key,partitioned:false});print(await s.get(key)===null);`
    },
    end
  );
}
