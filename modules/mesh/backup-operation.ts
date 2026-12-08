import type {Options,Result} from "../argon2id/derive";
import {decodeHex,isHex} from "../bytes/hex";
import {encodeUtf8} from "../text/utf8";
import {writeRecovery} from "./recovery";
import type {Recovery} from "./recovery";
import type {KeyProvider} from "./keys";
import {parseBackup,recoveryKeys,sealBackup,openBackup} from "./backup";
import type {RecoveryKeys} from "./backup";
import {newBackupPassword,validPasswordText} from "./passphrase";

// Providers copy inputs before returning. Importing this contract binds no service.
export interface Derivation {
  start:(password:number[],salt:number[],options:Options)=>Result;
  poll:(id:number)=>Result;
  cancel:(id:number)=>Result;
}
export type BackupResult={state:"pending"}|{state:"sealed";text:string}|
  {state:"opened";recovery:Recovery}|{state:"cancelled"}|{state:"error";error:string};
export interface BackupOperation {poll:()=>BackupResult;cancel:()=>BackupResult}
export function failedBackup(error:string):BackupOperation {
  const result:BackupResult={state:"error",error};return {poll:()=>result,cancel:()=>result};
}
function clear(bytes:number[]) {for(let i=0;i<bytes.length;i++) bytes[i]=0;}
function derive(password:string,salt:string,provider:Derivation,finish:(keys:RecoveryKeys)=>BackupResult):BackupOperation {
  if(!validPasswordText(password)) return failedBackup("password-text");
  const bytes=encodeUtf8(password),saltBytes=decodeHex(salt);
  if(saltBytes===undefined || saltBytes.length!==16) {clear(bytes);return failedBackup("format");}
  let complete:((keys:RecoveryKeys)=>BackupResult)|undefined=finish;
  let final:BackupResult|undefined,id=0;
  function fail(error:string):BackupResult {complete=undefined;final={state:"error",error};return final;}
  const started=provider.start(bytes,saltBytes,{memoryKiB:65536,passes:3,lanes:1,length:64});
  clear(bytes);clear(saltBytes);
  if(started.state==="started" && started.id>=1 && started.id<=2147483647 && Math.floor(started.id)===started.id) id=started.id;
  else {
    if(started.state==="done") clear(started.bytes);
    fail(started.state==="error"?started.error:"protocol");
  }
  function poll():BackupResult {
    if(final!==undefined) return final;
    const reply=provider.poll(id);
    if(reply.state==="pending") return {state:"pending"};
    // A terminal provider result is consumed exactly once.
    if(reply.state==="started") {provider.cancel(id);id=0;return fail("protocol");}
    id=0;
    if(reply.state==="cancelled") {complete=undefined;final={state:"cancelled"};return final;}
    if(reply.state!=="done") return fail(reply.error);
    const keys=recoveryKeys(reply.bytes);clear(reply.bytes);
    if(keys===undefined) return fail("protocol");
    const callback=complete;complete=undefined;
    final=callback===undefined?{state:"cancelled"}:callback(keys);
    clear(keys.seal);return final;
  }
  function cancel():BackupResult {
    if(final!==undefined) return final;
    if(id) provider.cancel(id);
    id=0;complete=undefined;final={state:"cancelled"};return final;
  }
  return {poll,cancel};
}
export function startSealBackup(recovery:Recovery,password:string,provider:Derivation,random:()=>string):BackupOperation {
  if(!newBackupPassword(password)) return failedBackup("password-policy");
  // Capture the complete private document before the asynchronous boundary.
  const captured:Recovery={keys:{accountId:recovery.keys.accountId,publicKey:recovery.keys.publicKey,
    privateKey:recovery.keys.privateKey},context:recovery.context};
  if(writeRecovery(captured)===undefined) return failedBackup("format");
  const salt=random(),nonceSource=random();
  if(!isHex(salt,32) || !isHex(nonceSource,32)) return failedBackup("random");
  const nonce=nonceSource.slice(0,24);
  return derive(password,salt,provider,keys=>{
    const text=sealBackup(captured,keys,salt,nonce);
    return text===undefined?{state:"error",error:"format"}:{state:"sealed",text};
  });
}
export function startOpenBackup(text:string,password:string,provider:Derivation,keys:KeyProvider):BackupOperation {
  const backup=parseBackup(text);
  if(backup===undefined) return failedBackup("format");
  // Existing passwords are not subjected to the new-password policy.
  return derive(password,backup.salt,provider,derived=>{
    const opened=openBackup(backup,derived,keys);
    return opened.ok?{state:"opened",recovery:opened.recovery}:{state:"error",error:opened.error};
  });
}
