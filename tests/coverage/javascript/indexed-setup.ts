// Each database starts with two rows ordered differently by primary key and by name.
export const factorySetup = `const factory=window.indexedDB;const name='library-records';
const read=<T>(r:IDBRequest<T>)=>new Promise<T>((resolve,reject)=>{r.addEventListener('success',()=>resolve(r.result),{once:true});r.addEventListener('error',()=>reject(r.error),{once:true});});
`;
export const setup =
  factorySetup +
  `const open=factory.open(name,3);open.onupgradeneeded=()=>{const db=open.result;const store=db.createObjectStore('items',{keyPath:'id',autoIncrement:true});store.createIndex('byName','name',{unique:true});store.createIndex('byTag','tags',{multiEntry:true});store.add({id:1,name:'pear',tags:['red','ripe']});store.add({id:2,name:'apple',tags:['green','ripe']});};
const db=await read(open);try{`;
export const cleanup = `}finally{db.close();await read(factory.deleteDatabase(name));}`;
export const data = `const tx=db.transaction('items','readwrite',{durability:'strict'});const store=tx.objectStore('items');const index=store.index('byName');`;
