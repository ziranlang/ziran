import type { secureBrowser } from "./secure-browser.ts";
// Standard Clear Key with a local, temporary session. No license service or media network requests.
const access = `const config:MediaKeySystemConfiguration={label:'local',initDataTypes:['keyids'],audioCapabilities:[{contentType:'audio/webm; codecs="opus"'}],videoCapabilities:[{contentType:'video/webm; codecs="vp8"',encryptionScheme:'cenc',robustness:''}],distinctiveIdentifier:'not-allowed',persistentState:'not-allowed',sessionTypes:['temporary']};const access=await window.navigator.requestMediaKeySystemAccess('org.w3.clearkey',[config]);`;
const keys = access + `const keys=await access.createMediaKeys();`;
const create = keys + `const session=keys.createSession('temporary');`;
const request =
  create +
  `const encode=(value:unknown)=>new window.TextEncoder().encode(JSON.stringify(value));const kid='AAECAwQFBgcICQoLDA0ODw';const id=Uint8Array.from({length:16},(_,i)=>i);const input=encode({kids:[kid]});`;
const message = `const next=new Promise<MediaKeyMessageEvent>(resolve=>session.addEventListener('message',resolve,{once:true}));`;
const generate = `await session.generateRequest('keyids',input);try{const event=await next;`;
const start = request + message + generate;
const update = `const bytes=window.crypto.getRandomValues(new Uint8Array(16));const material=window.btoa(String.fromCharCode(...bytes)).replaceAll('+','-').replaceAll('/','_').replaceAll('=','');const changed=new Promise<Event>(resolve=>session.addEventListener('keystatuseschange',resolve,{once:true}));await session.update(encode({keys:[{kty:'oct',kid,k:material}],type:'temporary'}));const change=await changed;`;
const end = `}finally{await session.close();}`;

export function encryptedMedia({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "Navigator.requestMediaKeySystemAccess",
    access + `print(access.keySystem,access.getConfiguration().label);`
  );
  group("MediaKeySystemAccess", access, {
    "": `print(access instanceof window.MediaKeySystemAccess,access.keySystem);`,
    prototype: `print(Object.getPrototypeOf(access)===window.MediaKeySystemAccess.prototype,access.constructor===window.MediaKeySystemAccess);`,
    createMediaKeys: `const keys=await access.createMediaKeys();print(keys instanceof window.MediaKeys,keys!==await access.createMediaKeys());`,
    getConfiguration: `const a=access.getConfiguration();const b=access.getConfiguration();print(a!==b,a.label,b.sessionTypes!.join(','));`,
    keySystem: `print(access.keySystem,access.keySystem==='org.w3.clearkey');`
  });
  group("MediaKeySystemConfiguration", access + `const c=access.getConfiguration();`, {
    audioCapabilities: `print(c.audioCapabilities!.length,c.audioCapabilities![0].contentType);`,
    videoCapabilities: `print(c.videoCapabilities!.length,c.videoCapabilities![0].contentType);`,
    distinctiveIdentifier: `print(c.distinctiveIdentifier);`,
    persistentState: `print(c.persistentState);`,
    initDataTypes: `print(c.initDataTypes!.join(','));`,
    label: `print(c.label,c.label===config.label);`,
    sessionTypes: `print(c.sessionTypes!.join(','));`
  });
  group(
    "MediaKeySystemMediaCapability",
    access + `const cap=access.getConfiguration().videoCapabilities![0];`,
    {
      contentType: `print(cap.contentType);`,
      encryptionScheme: `print(cap.encryptionScheme);`,
      robustness: `print(cap.robustness==='');`
    }
  );
  group("MediaKeys", keys, {
    "": `print(keys instanceof window.MediaKeys,keys.createSession().sessionId==='');`,
    prototype: `print(Object.getPrototypeOf(keys)===window.MediaKeys.prototype,keys.constructor===window.MediaKeys);`,
    createSession: `const session=keys.createSession();print(session instanceof window.MediaKeySession,session.keyStatuses.size);`,
    setServerCertificate: `print(await keys.setServerCertificate(new Uint8Array([1,2,3])));`,
    getStatusForPolicy: `print(await keys.getStatusForPolicy({minHdcpVersion:'1.0'}));`
  });
  run(
    "MediaKeysPolicy.minHdcpVersion",
    keys + `print(await keys.getStatusForPolicy({minHdcpVersion:'2.2'}));`
  );
  group("HTMLMediaElement", keys + `const v=window.document.createElement('video');`, {
    mediaKeys: `print(v.mediaKeys===null);await v.setMediaKeys(keys);print(v.mediaKeys===keys);await v.setMediaKeys(null);`,
    setMediaKeys: `await v.setMediaKeys(keys);print(v.mediaKeys===keys);await v.setMediaKeys(null);print(v.mediaKeys===null);`
  });
  group(
    "MediaKeySession",
    start,
    {
      "": `print(session instanceof window.MediaKeySession,session instanceof window.EventTarget);`,
      prototype: `print(Object.getPrototypeOf(session)===window.MediaKeySession.prototype,session.constructor===window.MediaKeySession);`,
      expiration: `print(Number.isNaN(session.expiration));`,
      generateRequest: `const info=JSON.parse(new window.TextDecoder().decode(event.message));print(info.kids[0]===kid,info.type);`,
      sessionId: `print(typeof session.sessionId,session.sessionId.length>0);`,
      keyStatuses:
        `const map=session.keyStatuses;print(map.size);` +
        update +
        `print(map===session.keyStatuses,map.size);`,
      update: update + `print(change.type,session.keyStatuses.get(id));`,
      onkeystatuseschange:
        `const notification=new Promise<Event>(resolve=>{session.onkeystatuseschange=resolve;});` +
        update +
        `print(await notification===change,change.target===session);`,
      remove:
        update +
        `const removed=new Promise<Event>(resolve=>session.addEventListener('keystatuseschange',resolve,{once:true}));await session.remove();await removed;print(session.keyStatuses.size,session.keyStatuses.get(id));`
    },
    end
  );
  run(
    "MediaKeySession.load",
    create +
      `const result=session.load('temporary');try{await result;}catch(e){print((e as Error).name);}`
  );
  run(
    "MediaKeySession.close",
    start +
      `await session.close();print(session.keyStatuses.size,await session.closed);` +
      end
  );
  run(
    "MediaKeySession.closed",
    start +
      `const closed=session.closed;await session.close();print(closed===session.closed,await closed);` +
      end
  );
  run(
    "MediaKeySession.onmessage",
    request +
      `const message=new Promise<MediaKeyMessageEvent>(resolve=>{session.onmessage=resolve;});` +
      message +
      generate +
      `print(await message===event,event.messageType);` +
      end
  );
  for (const method of ["addEventListener", "removeEventListener"]) {
    run(
      "MediaKeySession." + method,
      request +
        `let calls=0;const listener=()=>calls++;session.addEventListener('message',listener);` +
        (method === "removeEventListener"
          ? `session.removeEventListener('message',listener);`
          : "") +
        message +
        generate +
        `print(calls,event.target===session);` +
        end
    );
  }
  run(
    "MediaKeySessionEventMap.message",
    start +
      `const e:MediaKeySessionEventMap['message']=event;print(e.type,e.isTrusted,e.messageType);` +
      end
  );
  run(
    "MediaKeySessionEventMap.keystatuseschange",
    start +
      update +
      `const e:MediaKeySessionEventMap['keystatuseschange']=change;print(e.type,e.isTrusted,e.target===session);` +
      end
  );
  group(
    "MediaKeyMessageEvent",
    start,
    {
      "": `print(event instanceof window.MediaKeyMessageEvent,event.type);`,
      prototype: `print(Object.getPrototypeOf(event)===window.MediaKeyMessageEvent.prototype,event.constructor===window.MediaKeyMessageEvent);`,
      message: `const payload=JSON.parse(new window.TextDecoder().decode(event.message));print(payload.kids.length,payload.kids[0]===kid);`,
      messageType: `print(event.messageType,event.isTrusted);`
    },
    end
  );
  group(
    "MediaKeyMessageEventInit",
    start +
      `const copy=new window.MediaKeyMessageEvent('message',{message:event.message,messageType:'license-renewal'});`,
    {
      message: `print(copy.message.byteLength===event.message.byteLength,new window.TextDecoder().decode(copy.message).includes(kid));`,
      messageType: `print(copy.messageType,event.messageType);`
    },
    end
  );
  const map = start + update + `const map=session.keyStatuses;`;
  group(
    "MediaKeyStatusMap",
    map,
    {
      "": `print(map instanceof window.MediaKeyStatusMap,map.size);`,
      prototype: `print(Object.getPrototypeOf(map)===window.MediaKeyStatusMap.prototype,map.constructor===window.MediaKeyStatusMap);`,
      size: `print(map.size,map===session.keyStatuses);`,
      has: `print(map.has(id),map.has(new Uint8Array(16)));`,
      get: `print(map.get(id),map.get(new Uint8Array(16))===undefined);`,
      entries: `const it=map.entries();const [k,v]=it.next().value!;print(new Uint8Array(k as ArrayBuffer).join(','),v,it.next().done);`,
      keys: `const it=map.keys();print(new Uint8Array(it.next().value as ArrayBuffer).join(','),it.next().done);`,
      values: `print(Array.from(map.values()).join(','));`,
      forEach: `map.forEach((value,key,owner)=>print(value,new Uint8Array(key as ArrayBuffer).join(','),owner===map));`,
      "[Symbol.iterator]": `const it=map[Symbol.iterator]();print(it.next().value![1],it.next().done);`
    },
    end
  );
  run(
    "MediaKeyStatusMapIterator.[Symbol.iterator]",
    map +
      `const it=map.entries();print(it[Symbol.iterator]()===it,it.next().value![1]);` +
      end
  );
}
