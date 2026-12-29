import type { secureBrowser } from "./secure-browser.ts";
import { factorySetup, setup, cleanup } from "./indexed-setup.ts";

export function indexedSchema({ run, group }: ReturnType<typeof secureBrowser>) {
  const open = factorySetup + `const request=factory.open(name,3);`;
  const finish = `const db=await read(request);try{print(db.version);` + cleanup;
  group(
    "IDBOpenDBRequest",
    open,
    {
      "": `print(request instanceof window.IDBOpenDBRequest,request instanceof window.IDBRequest,request.readyState);`,
      prototype: `print(Object.getPrototypeOf(request)===window.IDBOpenDBRequest.prototype,request.constructor===window.IDBOpenDBRequest);`,
      onupgradeneeded: `request.onupgradeneeded=e=>print(e.oldVersion,e.newVersion,request.transaction!.mode);`,
      addEventListener: `request.addEventListener('upgradeneeded',e=>print(e.type,e.currentTarget===request,request.result.version),{once:true});`,
      removeEventListener: `const listener=()=>print('removed');request.addEventListener('upgradeneeded',listener);request.removeEventListener('upgradeneeded',listener);request.addEventListener('upgradeneeded',()=>print('kept'));`
    },
    finish
  );
  run(
    "IDBOpenDBRequestEventMap.upgradeneeded",
    open +
      `request.addEventListener('upgradeneeded',(e:IDBOpenDBRequestEventMap['upgradeneeded'])=>print(e.type,e instanceof window.IDBVersionChangeEvent,e.oldVersion,e.newVersion));` +
      finish
  );
  const upgrade = open + `request.onupgradeneeded=()=>{const db=request.result;`;
  const done = `};` + finish;
  group(
    "IDBDatabase",
    upgrade,
    {
      createObjectStore: `const s=db.createObjectStore('items',{keyPath:'id'});print(s.name,s.keyPath,db.objectStoreNames.contains('items'));`,
      deleteObjectStore: `db.createObjectStore('items');print(db.objectStoreNames.length);db.deleteObjectStore('items');print(db.objectStoreNames.length);`
    },
    done
  );
  group(
    "IDBObjectStore",
    upgrade + `const store=db.createObjectStore('items');`,
    {
      createIndex: `const i=store.createIndex('byName','name');print(i.name,i.keyPath,store.indexNames.contains(i.name));`,
      deleteIndex: `store.createIndex('byName','name');print(store.indexNames.length);store.deleteIndex('byName');print(store.indexNames.length);`
    },
    done
  );
  group(
    "IDBObjectStoreParameters",
    upgrade,
    {
      autoIncrement: `let reads=0;const s=db.createObjectStore('items',{get autoIncrement(){reads++;return true;}});const add=s.add('first');add.onsuccess=()=>print(reads,s.autoIncrement,add.result);`,
      keyPath: `let reads=0;const s=db.createObjectStore('items',{get keyPath(){reads++;return ['a','b'];}});const add=s.add({a:1,b:3});add.onsuccess=()=>print(reads,JSON.stringify(s.keyPath),JSON.stringify(add.result));`
    },
    done
  );
  for (const key of ["unique", "multiEntry"]) {
    run(
      "IDBIndexParameters." + key,
      upgrade +
        `let reads=0;const s=db.createObjectStore('items');const index=s.createIndex('byTag','tag',{get ${key}(){reads++;return true;}});print(reads,index.${key});` +
        done
    );
  }
  group(
    "IDBDatabase",
    setup,
    {
      "": `print(db instanceof window.IDBDatabase,db===open.result,db instanceof EventTarget);`,
      prototype: `print(Object.getPrototypeOf(db)===window.IDBDatabase.prototype,db.constructor===window.IDBDatabase);`,
      name: `print(db.name,db.name===name);`,
      version: `print(db.version,db.version===open.result.version);`,
      objectStoreNames: `print(db.objectStoreNames.length,db.objectStoreNames.item(0),db.objectStoreNames.contains('absent'));`,
      transaction: `const tx=db.transaction('items');print(tx.mode,tx.db===db,tx.objectStore('items').name);`,
      close: `db.close();try{db.transaction('items');}catch(error){print((error as Error).name);}`
    },
    cleanup
  );
  for (const field of ["name", "version"]) {
    run(
      "IDBDatabaseInfo." + field,
      setup +
        `const item=(await factory.databases()).find(d=>d.name===name)!;print(item.${field},item.${field}===db.${field});` +
        cleanup
    );
  }
  // A second open is blocked until the first connection actually closes.
  const second = `const upgrade=factory.open(name,4);`;
  const complete =
    `const next=await read(upgrade);print(next.version);next.close();` + cleanup;
  group(
    "IDBDatabase",
    setup,
    {
      onversionchange: `db.onversionchange=e=>{print(e.oldVersion,e.newVersion,e.target===db);db.close();};`,
      addEventListener: `db.addEventListener('versionchange',e=>{print(e.type,e.target===db);db.close();},{once:true});`,
      removeEventListener: `const removed=()=>print('removed');db.addEventListener('versionchange',removed);db.removeEventListener('versionchange',removed);db.addEventListener('versionchange',()=>{print('kept');db.close();});`
    },
    second + complete
  );
  run(
    "IDBDatabaseEventMap.versionchange",
    setup +
      `db.addEventListener('versionchange',(e:IDBDatabaseEventMap['versionchange'])=>{print(e.type,e.oldVersion,e.newVersion);db.close();});` +
      second +
      complete
  );
  run(
    "IDBOpenDBRequest.onblocked",
    setup +
      second +
      `upgrade.onblocked=e=>{print(e.type,e.oldVersion,e.newVersion);db.close();};` +
      complete
  );
  run(
    "IDBOpenDBRequestEventMap.blocked",
    setup +
      second +
      `upgrade.addEventListener('blocked',(e:IDBOpenDBRequestEventMap['blocked'])=>{print(e.target===upgrade,e.oldVersion,e.newVersion);db.close();});` +
      complete
  );
  // close() is graceful and does not dispatch the forced-close event. Exercise
  // close listeners directly on the real connection without force-closing storage.
  run(
    "IDBDatabase.onclose",
    setup +
      `let hits=0;db.onclose=e=>{if(e.target===db)hits++;};db.dispatchEvent(new Event('close'));db.onclose=null;db.dispatchEvent(new Event('close'));print(hits);` +
      cleanup
  );
  run(
    "IDBDatabaseEventMap.close",
    setup +
      `db.addEventListener('close',(e:IDBDatabaseEventMap['close'])=>print(e.type,e.currentTarget===db),{once:true});db.dispatchEvent(new Event('close'));db.dispatchEvent(new Event('close'));` +
      cleanup
  );
}
