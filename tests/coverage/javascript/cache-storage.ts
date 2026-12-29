import type { secureBrowser } from "./secure-browser.ts";

const storage = `const store=window.caches;const key=window.origin+'/item?v=1';try{`;
const start = storage + `const c=await store.open('notes');`;
const saved = start + `await c.put(key,new window.Response('first'));`;
const end = `}finally{await store.delete('notes');}`;

export function cacheStorage({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "WindowOrWorkerGlobalScope.caches",
    storage + `print(store===window.caches,await store.has('notes'));` + end
  );
  group(
    "CacheStorage",
    storage,
    {
      "": `print(store instanceof window.CacheStorage,store===window.caches);`,
      prototype: `print(Object.getPrototypeOf(store)===window.CacheStorage.prototype,store.constructor===window.CacheStorage);`,
      open: `const first=await store.open('notes');await first.put(key,new window.Response('saved'));print(await (await (await store.open('notes')).match(key))!.text());`,
      delete: `await store.open('notes');print(await store.delete('notes'),await store.delete('notes'));`,
      has: `print(await store.has('notes'));await store.open('notes');print(await store.has('notes'));`,
      keys: `print((await store.keys()).length);await store.open('notes');print((await store.keys()).join(','));`,
      match: `print(await store.match(key)===undefined);await (await store.open('notes')).put(key,new window.Response('ok'));print(await (await store.match(key))!.text());`
    },
    end
  );
  // The loopback server closes after navigation. Check rejection before network I/O.
  group(
    "Cache",
    start,
    {
      "": `print(c instanceof window.Cache,(await c.keys()).length);`,
      prototype: `print(Object.getPrototypeOf(c)===window.Cache.prototype,c.constructor===window.Cache);`,
      add: `try{await c.add(new window.Request(key,{method:'POST'}));}catch(e){print((e as Error).name,(await c.keys()).length);}`,
      addAll: `await c.addAll([]);try{await c.addAll(['data:text/plain,hello']);}catch(e){print((e as Error).name,(await c.keys()).length);}`
    },
    end
  );
  group(
    "Cache",
    saved,
    {
      put: `const value=new window.Response('second');await c.put(key,value);print(value.bodyUsed,await (await c.match(key))!.text(),(await c.keys()).length);`,
      delete: `print(await c.delete(key),await c.delete(key),await c.match(key)===undefined);`,
      keys: `await c.put(key+'2',new window.Response('next'));print((await c.keys()).map(r=>new window.URL(r.url).search).join(','));`,
      match: `const first=await c.match(key);print(await first!.text(),await (await c.match(key))!.text());`,
      matchAll: `await c.put(key+'2',new window.Response('next'));const values=await c.matchAll();print(values.length,await values[0].text(),await values[1].text());`
    },
    end
  );
  group(
    "CacheQueryOptions",
    saved,
    {
      ignoreMethod: `const post=new window.Request(key,{method:'POST'});print(await c.match(post)===undefined,await (await c.match(post,{ignoreMethod:true}))!.text());`,
      ignoreSearch: `print(await c.match(key+'2')===undefined,await (await c.match(key+'2',{ignoreSearch:true}))!.text());`,
      ignoreVary: `const r=new window.Request(key,{headers:{'X-Test':'yes'}});await c.put(r,new window.Response('other',{headers:{Vary:'X-Test'}}));print(await c.match(key)===undefined,await (await c.match(key,{ignoreVary:true}))!.text());`
    },
    end
  );
  run(
    "MultiCacheQueryOptions.cacheName",
    saved +
      `print(await store.match(key,{cacheName:'missing'})===undefined,await (await store.match(key,{cacheName:'notes'}))!.text());` +
      end
  );
}
