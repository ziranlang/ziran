import type { secureBrowser } from "./secure-browser.ts";
import { setup, data, cleanup } from "./indexed-setup.ts";

const rows = `const names=(rows:{name:string}[])=>rows.map(row=>row.name).join(',');`;

export function indexedRecords({ group }: ReturnType<typeof secureBrowser>) {
  group(
    "IDBObjectStore",
    setup + data + rows,
    {
      "": `print(store instanceof window.IDBObjectStore,store===tx.objectStore('items'));`,
      prototype: `print(Object.getPrototypeOf(store)===window.IDBObjectStore.prototype,store.constructor===window.IDBObjectStore);`,
      add: `const item={name:'plum'};print(await read(store.add(item)),'id' in item,names(await read(store.getAll())));`,
      autoIncrement: `print(store.autoIncrement,await read(store.add({name:'lime'})));`,
      clear: `print(await read(store.count()),await read(store.clear()),await read(store.count()));`,
      count: `print(await read(store.count()),await read(store.count(window.IDBKeyRange.lowerBound(1,true))));`,
      delete: `await read(store.delete(1));print(await read(store.get(1)),names(await read(store.getAll())));`,
      get: `const item=await read(store.get(1));item.name='changed';print((await read(store.get(1))).name,await read(store.get(7)));`,
      getAll: `print(names(await read(store.getAll())),names(await read(store.getAll(undefined,1))));`,
      getAllKeys: `print((await read(store.getAllKeys())).join(','),(await read(store.getAllKeys(window.IDBKeyRange.lowerBound(2)))).join(','));`,
      getKey: `print(await read(store.getKey(2)),await read(store.getKey(7)));`,
      index: `print(store.index('byName')===index);try{store.index('missing');}catch(e){print((e as Error).name);}`,
      indexNames: `print(Array.from(store.indexNames).join(','),store.indexNames.contains('byTag'));`,
      keyPath: `print(store.keyPath,(await read(store.get(1)))[store.keyPath as string]);`,
      name: `print(store.name,tx.objectStoreNames.contains(store.name));`,
      openCursor: `const c=(await read(store.openCursor(undefined,'prev')))!;print(c.value.name,c.key,c.source===store);`,
      openKeyCursor: `const c=(await read(store.openKeyCursor()))!;print(c.primaryKey,'value' in c,c.source===store);`,
      put: `print(await read(store.put({id:1,name:'lemon'})),names(await read(store.getAll())));`,
      transaction: `print(store.transaction===tx,store.transaction.db===db);`
    },
    cleanup
  );
  group(
    "IDBIndex",
    setup + data + rows,
    {
      "": `print(index instanceof window.IDBIndex,index===store.index('byName'));`,
      prototype: `print(Object.getPrototypeOf(index)===window.IDBIndex.prototype,index.constructor===window.IDBIndex);`,
      count: `print(await read(index.count()),await read(store.index('byTag').count('ripe')));`,
      get: `print((await read(index.get('apple'))).id,await read(index.get('absent')));`,
      getAll: `print(names(await read(index.getAll())),names(await read(index.getAll(undefined,1))));`,
      getAllKeys: `print((await read(index.getAllKeys())).join(','),(await read(index.getAllKeys('pear'))).join(','));`,
      getKey: `print(await read(index.getKey('pear')),await read(index.getKey('absent')));`,
      keyPath: `print(index.keyPath,store.index('byTag').keyPath);`,
      multiEntry: `const tags=store.index('byTag');print(index.multiEntry,tags.multiEntry,await read(tags.count()));`,
      name: `print(index.name,store.indexNames.contains(index.name));`,
      objectStore: `print(index.objectStore===store,index.objectStore.transaction===tx);`,
      openCursor: `const c=(await read(index.openCursor()))!;print(c.key,c.primaryKey,c.value.name,c.source===index);`,
      openKeyCursor: `const c=(await read(index.openKeyCursor(undefined,'prev')))!;print(c.key,c.primaryKey,'value' in c);`,
      unique: `print(index.unique,store.index('byTag').unique);`
    },
    cleanup
  );
  const cursor =
    setup + data + `const request=index.openCursor();const c=(await read(request))!;`;
  const next = `const next=(await read(request))!;print(next===c,next.key,next.primaryKey);`;
  group(
    "IDBCursor",
    cursor,
    {
      "": `print(c instanceof window.IDBCursor,c instanceof window.IDBCursorWithValue);`,
      prototype: `print(Object.getPrototypeOf(Object.getPrototypeOf(c))===window.IDBCursor.prototype);`,
      advance: `c.advance(1);` + next,
      continue: `c.continue('pear');` + next,
      continuePrimaryKey: `c.continuePrimaryKey('pear',1);` + next,
      delete: `const id=c.primaryKey;await read(c.delete());print(await read(store.get(id)),await read(store.count()));`,
      direction: `print(c.direction,(await read(index.openCursor(undefined,'prevunique')))!.direction);`,
      key: `print(c.key);c.continue();` + next,
      primaryKey: `print(c.primaryKey,(await read(store.get(c.primaryKey))).name);`,
      request: `print(c.request===request,c.request.result===c);`,
      source: `print(c.source===index,c.source===store);`,
      update: `const item=c.value;item.name='lemon';print(await read(c.update(item)),(await read(store.get(item.id))).name);`
    },
    cleanup
  );
  group(
    "IDBCursorWithValue",
    cursor,
    {
      "": `print(c instanceof window.IDBCursorWithValue,'value' in c);`,
      prototype: `print(Object.getPrototypeOf(c)===window.IDBCursorWithValue.prototype,c.constructor===window.IDBCursorWithValue);`,
      value: `print(c.value.id,c.value.name);c.continue();await read(request);print(c.value.id,c.value.name);`
    },
    cleanup
  );
}
