import type { browserProbes } from "./browser.ts";

const permissions = `const p=window.navigator.permissions;`;
const status = permissions + `const s=await p.query({name:'geolocation'});`;
const geo = `const g=window.navigator.geolocation;`;
// Only exercise denial in the harness's opaque document. Do not prompt for location.
const denied =
  status +
  `if(s.state!=='denied')throw Error('expected a denied geolocation permission');` +
  geo;
const failure =
  denied +
  `const err=await new Promise<GeolocationPositionError>((resolve,reject)=>g.getCurrentPosition(()=>reject(Error('unexpected position')),resolve));`;

export function pagePermissions({ run }: ReturnType<typeof browserProbes>) {
  run(
    "Navigator.permissions",
    permissions +
      `print(p===window.navigator.permissions,p instanceof window.Permissions,Reflect.set(window.navigator,'permissions',null));`
  );
  run(
    "Permissions",
    permissions +
      `print(Object.prototype.toString.call(p));try{Reflect.construct(window.Permissions,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "Permissions.prototype",
    permissions +
      `print(Object.getPrototypeOf(p)===window.Permissions.prototype,p.constructor===window.Permissions);`
  );
  run(
    "Permissions.query",
    status +
      `print(s instanceof window.PermissionStatus);try{await Reflect.apply(p.query,p,[{name:'invalid'}]);}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "PermissionDescriptor.name",
    permissions +
      `const o:PermissionDescriptor={name:'geolocation'};const first=await p.query(o);o.name='notifications';const second=await p.query(o);print(first.name,second.name);`,
    true
  );
  const probe = (key: string, body: string) =>
    run("PermissionStatus" + key, status + body, true);
  probe(
    "",
    `print(s instanceof window.EventTarget,Object.prototype.toString.call(s));`
  );
  probe(
    ".prototype",
    `print(Object.getPrototypeOf(s)===window.PermissionStatus.prototype,Object.getPrototypeOf(window.PermissionStatus.prototype)===window.EventTarget.prototype);`
  );
  probe(".name", `print(s.name,Reflect.set(s,'name','notifications'),s.name);`);
  probe(".state", `print(s.state,Reflect.set(s,'state','granted'),s.state);`);
  probe(
    ".onchange",
    `let n=0;s.onchange=e=>{if(e.target===s)n++;};s.dispatchEvent(new window.Event('change'));s.onchange=null;s.dispatchEvent(new window.Event('change'));print(n);`
  );
  for (const op of ["add", "remove"]) {
    probe(
      "." + op + "EventListener",
      `let n=0;const f=()=>n++;s.addEventListener('change',f);s.${op}EventListener('change',f);s.dispatchEvent(new window.Event('change'));print(n);`
    );
  }
  run(
    "PermissionStatusEventMap.change",
    status +
      `s.addEventListener('change',(e:PermissionStatusEventMap['change'])=>print(e.type,e.target===s,e.bubbles));s.dispatchEvent(new window.Event('change'));`,
    true
  );
  run(
    "Navigator.geolocation",
    geo +
      `print(g===window.navigator.geolocation,g instanceof window.Geolocation,Reflect.set(window.navigator,'geolocation',null));`
  );
  run(
    "Geolocation",
    geo +
      `print(Object.prototype.toString.call(g));try{Reflect.construct(window.Geolocation,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "Geolocation.prototype",
    geo +
      `print(Object.getPrototypeOf(g)===window.Geolocation.prototype,g.constructor===window.Geolocation);`
  );
  run(
    "Geolocation.getCurrentPosition",
    failure + `print(err.code===err.PERMISSION_DENIED,err.message.length>0);`,
    true
  );
  run(
    "Geolocation.watchPosition",
    denied +
      `const err=await new Promise<GeolocationPositionError>((resolve,reject)=>{const id=g.watchPosition(()=>reject(Error('unexpected position')),e=>{g.clearWatch(id);resolve(e);});});print(err.code===err.PERMISSION_DENIED);`,
    true
  );
  run(
    "Geolocation.clearWatch",
    denied +
      `let calls=0;const id=g.watchPosition(()=>calls++,()=>calls++);g.clearWatch(id);g.clearWatch(id);await new Promise<void>(resolve=>g.getCurrentPosition(()=>resolve(),()=>resolve()));print(calls);`,
    true
  );
  run(
    "GeolocationPositionError",
    failure +
      `print(err instanceof window.GeolocationPositionError,Object.prototype.toString.call(err));`,
    true
  );
  for (const [key, body] of Object.entries({
    prototype: `print(Object.getPrototypeOf(err)===window.GeolocationPositionError.prototype,err.constructor===window.GeolocationPositionError);`,
    code: `print(err.code,Reflect.set(err,'code',0),err.code);`,
    message: `print(err.message.length>0,Reflect.set(err,'message',''),err.message.length>0);`
  })) {
    run("GeolocationPositionError." + key, failure + body, true);
  }
  for (const key of ["PERMISSION_DENIED", "POSITION_UNAVAILABLE", "TIMEOUT"]) {
    run(
      "GeolocationPositionError." + key,
      failure +
        `print(err.${key},err.${key}===window.GeolocationPositionError.${key},Reflect.set(err,'${key}',9));`,
      true
    );
  }
  for (const [key, value] of [
    ["enableHighAccuracy", "false"],
    ["maximumAge", "500"],
    ["timeout", "5000"]
  ]) {
    run(
      "PositionOptions." + key,
      denied +
        `let reads=0;const opts:PositionOptions={get ${key}(){reads++;return ${value};}};const err=await new Promise<GeolocationPositionError>((resolve,reject)=>g.getCurrentPosition(()=>reject(Error('unexpected position')),resolve,opts));print(reads,err.code===err.PERMISSION_DENIED);`,
      true
    );
  }
}
