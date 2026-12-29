import type { secureBrowser } from "./secure-browser.ts";
import { setup, data, cleanup } from "./indexed-setup.ts";

export function indexedTransactions({ run, group }: ReturnType<typeof secureBrowser>) {
  const start = setup + data;
  const get = start + `const request=store.get(1);`;
  const duplicate = `const request=store.add({id:1,name:'duplicate'});`;
  const failed = `try{await read(request);}catch(error){print((error as Error).name,request.error!.name);}`;
  group(
    "IDBRequest",
    get,
    {
      "": `print(request instanceof window.IDBRequest,request instanceof EventTarget,(await read(request)).name);`,
      prototype: `print(Object.getPrototypeOf(request)===window.IDBRequest.prototype,request.constructor===window.IDBRequest);`,
      readyState: `print(request.readyState);await read(request);print(request.readyState);`,
      result: `try{print(request.result);}catch(error){print((error as Error).name);}await read(request);print(request.result.id,request.result.name);`,
      source: `print(request.source===store,index.get('pear').source===index);`,
      transaction: `print(request.transaction===tx,open.transaction===null);`,
      onsuccess: `request.onsuccess=e=>print(e.type,e.target===request,request.result.name);await read(request);`,
      addEventListener: `request.addEventListener('success',e=>print(e.type,e.currentTarget===request,request.result.id),{once:true});await read(request);`,
      removeEventListener: `const listener=()=>print('removed');request.addEventListener('success',listener);request.removeEventListener('success',listener);print((await read(request)).name);`
    },
    cleanup
  );
  run(
    "IDBRequest.error",
    start +
      duplicate +
      `try{print(request.error);}catch(error){print((error as Error).name);}` +
      failed +
      cleanup
  );
  run(
    "IDBRequest.onerror",
    start +
      duplicate +
      `request.onerror=e=>{e.preventDefault();print(e.type,e.defaultPrevented,request.error!.name);};` +
      failed +
      `print(await read(store.count()));` +
      cleanup
  );
  run(
    "IDBRequestEventMap.success",
    get +
      `request.addEventListener('success',(e:IDBRequestEventMap['success'])=>print(e.target===request,e.bubbles,request.result.name));await read(request);` +
      cleanup
  );
  run(
    "IDBRequestEventMap.error",
    start +
      duplicate +
      `request.addEventListener('error',(e:IDBRequestEventMap['error'])=>print(e.target===request,e.bubbles,e.cancelable));` +
      failed +
      cleanup
  );
  const settle = `const done=new Promise<string>(resolve=>{tx.addEventListener('complete',()=>resolve('complete'));tx.addEventListener('abort',()=>resolve('abort'));});`;
  const check = `const count=async()=>read(db.transaction('items').objectStore('items').count());`;
  group(
    "IDBTransaction",
    start + settle + check,
    {
      "": `print(tx instanceof window.IDBTransaction,tx instanceof EventTarget,await done);`,
      prototype: `print(Object.getPrototypeOf(tx)===window.IDBTransaction.prototype,tx.constructor===window.IDBTransaction);`,
      db: `print(tx.db===db,tx.db.name);`,
      mode: `print(tx.mode,db.transaction('items').mode);`,
      durability: `print(tx.durability,db.transaction('items','readonly',{durability:'relaxed'}).durability);`,
      objectStore: `print(tx.objectStore('items')===store);try{tx.objectStore('missing');}catch(e){print((e as Error).name);}`,
      objectStoreNames: `print(tx.objectStoreNames.item(0),tx.objectStoreNames.contains('items'),tx.objectStoreNames.length);`,
      abort: `await read(store.clear());tx.abort();print(await done,await count());`,
      commit: `store.delete(1);tx.commit();print(await done,await count());`,
      error: duplicate + `print(tx.error,await done,tx.error!.name,await count());`,
      addEventListener: `tx.addEventListener('complete',e=>print(e.type,e.currentTarget===tx),{once:true});store.count();await done;`,
      removeEventListener: `const removed=()=>print('removed');tx.addEventListener('complete',removed);tx.removeEventListener('complete',removed);store.count();print(await done);`
    },
    cleanup
  );
  run(
    "IDBTransactionOptions.durability",
    setup +
      `let reads=0;const options:IDBTransactionOptions={get durability(){reads++;return 'relaxed' as const;}};const tx=db.transaction('items','readwrite',options);print(reads,tx.durability);` +
      cleanup
  );
  for (const [owner, target, events] of [
    ["IDBTransaction", "tx", "abort complete error"],
    ["IDBDatabase", "db", "abort error"]
  ]) {
    for (const event of events.split(" ")) {
      const action =
        event === "abort"
          ? `tx.abort();`
          : event === "error"
            ? duplicate
            : `store.count();`;
      const observe = `print(e.type,e.currentTarget===${target},e.target===${event === "error" ? "request" : "tx"},e.bubbles);`;
      const end = action + `print(await done);` + cleanup;
      run(
        owner + ".on" + event,
        start + settle + `${target}.on${event}=e=>{${observe}};` + end
      );
      run(
        owner + "EventMap." + event,
        start +
          settle +
          `${target}.addEventListener('${event}',(e:${owner}EventMap['${event}'])=>{${observe}},{once:true});` +
          end
      );
    }
  }
}
