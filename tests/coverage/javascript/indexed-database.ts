import type { browserProbes } from "./browser.ts";

export function indexedDatabase({ run }: ReturnType<typeof browserProbes>) {
  const factory = `const db=window.indexedDB;`;
  run(
    "IDBFactory",
    factory +
      `print(db instanceof window.IDBFactory,db===window.indexedDB,db.cmp([2,'a'],[2,'b']));`
  );
  run(
    "IDBFactory.prototype",
    factory +
      `print(Object.getPrototypeOf(db)===window.IDBFactory.prototype,db.constructor===window.IDBFactory);try{Reflect.apply(db.cmp,{},[1,2]);}catch(e){print((e as Error).name);}`
  );
  run(
    "IDBFactory.cmp",
    factory +
      `print(db.cmp(1,new Date(0)),db.cmp(new Uint8Array([1,2]),new Uint8Array([1,1])),db.cmp([3,'key'],[3,'key']));try{db.cmp(NaN,0);}catch(e){print((e as Error).name);}`
  );
  // The oracle's opaque document must deny persistent storage. Exercise both
  // argument conversion and access control without touching a real origin's data.
  const opaque =
    factory + `if(window.origin!=='null')throw Error('expected opaque origin');`;
  run(
    "IDBFactory.open",
    opaque +
      `try{db.open('probe',0);}catch(e){print((e as Error).name);}try{db.open('probe',1);}catch(e){print((e as Error).name);}`
  );
  run(
    "IDBFactory.deleteDatabase",
    opaque +
      `let reads=0;const name={toString(){reads++;return 'probe';}};try{Reflect.apply(db.deleteDatabase,db,[name]);}catch(e){print(reads,(e as Error).name);}`
  );
  run(
    "IDBFactory.databases",
    opaque +
      `const pending=db.databases();print(pending instanceof Promise);try{print((await pending).length);}catch(e){print((e as Error).name);}`,
    true
  );
}
