import type { Probes } from "../typescript/probes.ts";
// Each reference process has its own volatile session storage. Leave it empty for the next fixture.
const store = `const s=globalThis.sessionStorage;if(s.length!==0)throw Error('expected empty session');try{s.setItem('probe','one');`;
const setup = `const manager=globalThis.navigator.locks;const name='ziran-library-probe';`;

export function storageLocks(p: Probes) {
  for (const [key, body] of Object.entries({
    sessionStorage: `print(s===globalThis.sessionStorage,globalThis.sessionStorage.getItem('probe'));`,
    Storage: `print(s instanceof Storage,Object.prototype.toString.call(s));`,
    "Storage.prototype": `print(Object.getPrototypeOf(s)===Storage.prototype,s.constructor===Storage);`,
    "Storage.clear": `s.setItem('second','two');print(s.length);s.clear();print(s.length,s.getItem('probe'));`,
    "Storage.getItem": `print(s.getItem('probe'),s.getItem('missing'));`,
    "Storage.setItem": `s.setItem('probe','two');print(s.length,s.getItem('probe'));`,
    "Storage.key": `print(s.key(0),s.key(1));`,
    "Storage.length": `print(s.length);s.setItem('second','two');print(s.length);s.removeItem('probe');print(s.length);`,
    "Storage.removeItem": `s.removeItem('missing');print(s.length);s.removeItem('probe');print(s.getItem('probe'),s.length);`
  })) {
    p.run(key, store + body + `}finally{s.clear();}`);
    if (key === "Storage") {
      // Node gives this class no toStringTag, which Web IDL requires. Chromium is the
      // reference instead.
      Object.assign(p.programs[p.programs.length - 1], {
        browser: true,
        secureContext: true
      });
    }
  }
  const run = (key: string, body: string) =>
    p.run(key, setup + body, undefined, "", true);
  run(
    "NavigatorLocks.locks",
    `print(manager===globalThis.navigator.locks,typeof manager.request,typeof manager.query);`
  );
  run(
    "LockManager",
    `print(manager.constructor.name,Object.prototype.toString.call(manager));`
  );
  run(
    "LockManager.prototype",
    `const proto=Object.getPrototypeOf(manager);print(proto.constructor.name,proto.request===manager.request,proto.query===manager.query);`
  );
  run(
    "LockManager.request",
    `const result=await manager.request(name,lock=>lock!.name+'-'+lock!.mode);print(result);`
  );
  run(
    "LockManager.query",
    `const before=await manager.query();const inside=await manager.request(name,()=>manager.query());const after=await manager.query();print(before.held!.length,inside.held!.length,after.held!.length);`
  );
  for (const [key, body] of Object.entries({
    Lock: `print(lock.constructor.name,Object.prototype.toString.call(lock));`,
    "Lock.prototype": `const proto=Object.getPrototypeOf(lock);print(proto.constructor.name,typeof Object.getOwnPropertyDescriptor(proto,'name')?.get);`,
    "Lock.name": `print(lock.name,lock.name===name);`,
    "Lock.mode": `print(lock.mode);`,
    "LockOptions.mode": `print(lock.mode,(await manager.query()).held![0].mode);`,
    "LockManagerSnapshot.held": `const snapshot=await manager.query();print(snapshot.held!.length,snapshot.held![0].name===lock.name);`,
    "LockInfo.name": `const info=(await manager.query()).held![0];print(info.name,info.name===name);`,
    "LockInfo.mode": `const info=(await manager.query()).held![0];print(info.mode,info.mode===lock.mode);`,
    "LockInfo.clientId": `const info=(await manager.query()).held![0];print(typeof info.clientId,info.clientId!.length>0,info.clientId===(await manager.query()).held![0].clientId);`
  })) {
    run(
      key,
      `await manager.request(name,{mode:'shared'},async value=>{const lock=value!;${body}});`
    );
  }
  run(
    "LockManagerSnapshot.pending",
    `let queued:Promise<string>|undefined;await manager.request(name,async()=>{queued=manager.request(name,l=>l!.mode);const snapshot=await manager.query();print(snapshot.pending!.length,snapshot.pending![0].name===name);});print(await queued);`
  );
  run(
    "LockOptions.ifAvailable",
    `await manager.request(name,async()=>{print(await manager.request(name,{ifAvailable:true},lock=>lock===null));});print(await manager.request(name,{ifAvailable:true},lock=>lock!==null));`
  );
  run(
    "LockOptions.signal",
    `const c=new AbortController();c.abort();try{await manager.request(name,{signal:c.signal},()=>print('acquired'));}catch(e){print((e as Error).name);}print((await manager.query()).held!.length);`
  );
  run(
    "LockOptions.steal",
    `try{await manager.request(name,{steal:true,mode:'shared'},()=>print('acquired'));}catch(e){print((e as Error).name);}print(await manager.request(name,{steal:true},lock=>lock!.mode));`
  );
}
