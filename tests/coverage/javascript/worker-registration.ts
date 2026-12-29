import type { secureBrowser } from "./secure-browser.ts";
// The script lives below /probe/ so this worker never takes over the test page.
const start = `const host=window.parent as Window & typeof globalThis;const workers=host.navigator.serviceWorker;const url=host.origin+'/probe/worker.js';const reg=await workers.register(url,{updateViaCache:'none'});try{const worker=reg.installing||reg.waiting||reg.active!;await new Promise<void>((resolve,reject)=>{const timer=host.setTimeout(()=>finish(Error('Activation timed out')),5000);function finish(error?:Error){host.clearTimeout(timer);worker.removeEventListener('statechange',check);if(error)reject(error);else resolve();}function check(){if(worker.state==='activated')finish();else if(worker.state==='redundant')finish(Error('Redundant worker'));}worker.addEventListener('statechange',check);check();});`;
const end = `}finally{await reg.unregister();}`;

export function workerRegistration({ group, run }: ReturnType<typeof secureBrowser>) {
  group(
    "ServiceWorkerRegistration",
    start,
    {
      active: `print(reg.active===worker,reg.active instanceof host.ServiceWorker);`,
      installing: `print(reg.installing===null,reg.active===worker);`,
      waiting: `print(reg.waiting===null,reg.active===worker);`,
      scope: `print(reg.scope===host.origin+'/probe/',(await workers.getRegistration(url))===reg,(await workers.getRegistration(host.origin+'/'))===undefined);`,
      updateViaCache: `print(reg.updateViaCache,(await workers.getRegistration(url))!.updateViaCache);`,
      update: `const result=await reg.update();print(result===reg,reg.active===worker,reg.installing===null);`,
      unregister: `print(await reg.unregister(),await workers.getRegistration(url)===undefined);`,
      navigationPreload: `print(reg.navigationPreload===reg.navigationPreload,reg.navigationPreload instanceof host.NavigationPreloadManager);`,
      cookies: `print(reg.cookies===reg.cookies,reg.cookies instanceof host.CookieStoreManager);`,
      getNotifications: `const list=await reg.getNotifications();print(Array.isArray(list),list.length);`,
      showNotification: `if(host.Notification.permission==='granted')throw Error('Expected a fresh permission state');try{await reg.showNotification('Local');}catch(e){print((e as Error).name,(await reg.getNotifications()).length);}`
    },
    end
  );
  group(
    "ServiceWorker",
    start,
    {
      scriptURL: `print(worker.scriptURL===url,worker.scriptURL===reg.active!.scriptURL);`,
      state: `print(worker.state,reg.active!.state,workers.controller===null);`,
      postMessage: `const channel=new host.MessageChannel();let timer=0;try{const answer=new Promise<string>((resolve,reject)=>{timer=host.setTimeout(()=>reject(Error('Reply timed out')),5000);channel.port1.onmessage=e=>resolve(e.data);channel.port1.onmessageerror=()=>reject(Error('Worker reply failed'));});worker.postMessage('roundtrip',[channel.port2]);print(await answer);}finally{host.clearTimeout(timer);channel.port1.close();channel.port2.close();}`
    },
    end
  );
  const preload = start + `const preload=reg.navigationPreload;`;
  group(
    "NavigationPreloadManager",
    preload,
    {
      enable: `await preload.enable();print((await preload.getState()).enabled);`,
      disable: `await preload.enable();await preload.disable();print((await preload.getState()).enabled);`,
      getState: `const before=await preload.getState();await preload.enable();const after=await preload.getState();print(before!==after,before.enabled,after.enabled);`,
      setHeaderValue: `await preload.setHeaderValue('local');print((await preload.getState()).headerValue);try{await preload.setHeaderValue('invalid\\nvalue');}catch(e){print((e as Error).name);}`
    },
    end
  );
  group(
    "NavigationPreloadState",
    preload,
    {
      enabled: `print((await preload.getState()).enabled);await preload.enable();print((await preload.getState()).enabled);`,
      headerValue: `print((await preload.getState()).headerValue);await preload.setHeaderValue('test');print((await preload.getState()).headerValue);`
    },
    end
  );
  const cookies =
    start +
    `const manager=reg.cookies;const subscription={name:'probe',url:reg.scope};`;
  group(
    "CookieStoreManager",
    cookies,
    {
      subscribe: `await manager.subscribe([subscription]);await manager.subscribe([subscription]);const list=await manager.getSubscriptions();print(list.length,list[0].name);`,
      unsubscribe: `await manager.subscribe([subscription]);await manager.unsubscribe([subscription]);print((await manager.getSubscriptions()).length);`,
      getSubscriptions: `print((await manager.getSubscriptions()).length);await manager.subscribe([subscription]);const list=await manager.getSubscriptions();print(list[0].url===reg.scope,list[0].name);`
    },
    end
  );
  run(
    "PushManagerAttribute.pushManager",
    start +
      `print(reg.pushManager===reg.pushManager,reg.pushManager instanceof host.PushManager);` +
      end
  );
  group(
    "PushManager",
    start + `const manager=reg.pushManager;`,
    {
      getSubscription: `print(await manager.getSubscription()===null);`,
      permissionState: `print(await manager.permissionState({userVisibleOnly:true}));`,
      subscribe: `try{await manager.subscribe({userVisibleOnly:true,applicationServerKey:new Uint8Array([1])});}catch(e){print((e as Error).name,await manager.getSubscription()===null);}`
    },
    end
  );
  run(
    "GetNotificationOptions.tag",
    start +
      `let reads=0;const list=await reg.getNotifications({get tag(){reads++;return 'probe';}});print(reads,list.length);` +
      end
  );
  group(
    "PushSubscriptionOptionsInit",
    start + `let reads=0;`,
    {
      applicationServerKey: `const options={userVisibleOnly:true,get applicationServerKey(){reads++;return new Uint8Array([1]);}};`,
      userVisibleOnly: `const options={get userVisibleOnly(){reads++;return true;},applicationServerKey:new Uint8Array([1])};`
    },
    `try{await reg.pushManager.subscribe(options);}catch(e){print(reads,(e as Error).name);}` +
      end
  );
  const query =
    start +
    `const query=async(options:ClientQueryOptions)=>{const channel=new host.MessageChannel();let timer=0;try{const reply=new Promise<boolean>((resolve,reject)=>{timer=host.setTimeout(()=>reject(Error('Client query timed out')),5000);channel.port1.onmessage=e=>resolve(e.data);});worker.postMessage(options,[channel.port2]);return await reply;}finally{host.clearTimeout(timer);channel.port1.close();channel.port2.close();}};`;
  group(
    "ClientQueryOptions",
    query,
    {
      includeUncontrolled: `print(await query({includeUncontrolled:false}),await query({includeUncontrolled:true}));`,
      type: `print(await query({includeUncontrolled:true,type:'window'}),await query({includeUncontrolled:true,type:'worker'}));`
    },
    end
  );
  // A second script at the same scope fires updatefound and replaces the worker.
  for (const [target, owner, event] of [
    ["reg", "ServiceWorkerRegistration", "updatefound"],
    ["worker", "ServiceWorker", "statechange"]
  ]) {
    const listen =
      start +
      `let calls=0;const handler=(e:${owner}EventMap['${event}'])=>{if(e.target===${target}&&e.isTrusted)calls++;};`;
    // Register the observer last so microtasks cannot resume before the handler.
    const replace =
      `const noticed=new Promise<void>((resolve,reject)=>{const timer=host.setTimeout(()=>reject(Error('Missing ${event}')),5000);${target}.addEventListener('${event}',e=>{host.clearTimeout(timer);print(e.type,e.target===${target},e.isTrusted);resolve();},{once:true});});await Promise.all([workers.register(host.origin+'/probe/next.js'),noticed]);print(calls);` +
      end;
    const attach = `${target}.addEventListener('${event}',handler);`;
    run(owner + ".addEventListener", listen + attach + replace);
    run(
      owner + ".removeEventListener",
      listen + attach + `${target}.removeEventListener('${event}',handler);` + replace
    );
    run(owner + ".on" + event, listen + `${target}.on${event}=handler;` + replace);
    run(
      owner + "EventMap." + event,
      listen + `${target}.addEventListener('${event}',handler,{once:true});` + replace
    );
  }
}
