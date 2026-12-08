import {decodeHex,encodeHex,isHex} from "../bytes/hex";
import {validBytes} from "../bytes/array";
import {encodeUtf8,decodeUtf8,byteLength} from "../text/utf8";
import {digestSha256} from "../crypto/sha256";
import {seal,open} from "../crypto/chacha20-poly1305";
import {readKeys,writeKeys} from "./keys";
import type {AccountKeys,KeyProvider} from "./keys";

export interface Recovery {keys:AccountKeys;context:string}
export interface RecoveryKeys {seal:number[];proof:string;verifier:string}
export interface Backup {salt:string;nonce:string;ciphertext:string;authenticated:string}
export type Recovered={ok:true;recovery:Recovery}|{ok:false;error:string};
const prefix="waozi-account-backup-v3\nalgorithm=ML-DSA-44\nkdf=Argon2id\nmemory_kib=65536\npasses=3\nlanes=1\nsalt=";
const nonceLabel="\nnonce=",cipherLabel="\nciphertext=";

// The current wire format has fixed work factors. Inspect before starting the
// KDF, so a file or node cannot choose weaker or unbounded derivation costs.
export function parseBackup(input:string):Backup|undefined {
  if(input.length>17000 || input.indexOf("\u0000")>=0) return undefined;
  const start=input.charCodeAt(0)===65279?1:0;
  let end=input.length;
  while(end>start && input.charCodeAt(end-1)<=32) end--;
  const text=input.slice(start,end),nonceAt=prefix.length+32+nonceLabel.length;
  const cipherAt=nonceAt+24+cipherLabel.length;
  if(text.slice(0,prefix.length)!==prefix || text.slice(prefix.length+32,nonceAt)!==nonceLabel ||
     text.slice(nonceAt+24,cipherAt)!==cipherLabel) return undefined;
  const salt=text.slice(prefix.length,prefix.length+32),nonce=text.slice(nonceAt,nonceAt+24),ciphertext=text.slice(cipherAt);
  if(!isHex(salt,32) || !isHex(nonce,24) || ciphertext.length<=32 || ciphertext.length>=16400 ||
     ciphertext.length%2!==0 || !isHex(ciphertext,ciphertext.length)) return undefined;
  return {salt,nonce,ciphertext,authenticated:text.slice(0,nonceAt+24)};
}
export function recoveryKeys(material:number[]):RecoveryKeys|undefined {
  if(material.length!==64 || !validBytes(material)) return undefined;
  const seal:number[]=[],input=encodeUtf8("waozi-account-backup-login-v3\n");
  for(let i=0;i<32;i++) {seal.push(material[i]);input.push(material[i+32]);}
  const proof=digestSha256(input);
  for(let i=0;i<input.length;i++) input[i]=0;
  if(proof===undefined) return undefined;
  const verifier=digestSha256(proof);
  return verifier===undefined?undefined:{seal,proof:encodeHex(proof),verifier:encodeHex(verifier)};
}
function validContext(context:string):boolean {
  if(context.length>127) return false;
  for(let i=0;i<context.length;i++) if(context.charCodeAt(i)<33 || context.charCodeAt(i)>126) return false;
  return true;
}
// The caller supplies fresh random salt/nonce and derives 64 bytes with
// Argon2id v1.3, 65536 KiB, 3 passes, 1 lane. No provider is imported here.
export function sealBackup(recovery:Recovery,derived:RecoveryKeys,salt:string,nonce:string):string|undefined {
  if(!isHex(salt,32) || !isHex(nonce,24) || !validContext(recovery.context)) return undefined;
  const key=writeKeys(recovery.keys),iv=decodeHex(nonce);
  if(key===undefined || iv===undefined) return undefined;
  const plain=encodeUtf8(key+(recovery.context===""?"":"self_context="+encodeHex(encodeUtf8(recovery.context))+"\n"));
  const authenticated=prefix+salt+nonceLabel+nonce;
  const sealed=seal(derived.seal,iv,plain,encodeUtf8(authenticated));
  for(let i=0;i<plain.length;i++) plain[i]=0;
  return sealed===undefined?undefined:authenticated+cipherLabel+encodeHex(sealed);
}
export function openBackup(backup:Backup,derived:RecoveryKeys,provider:KeyProvider):Recovered {
  // Do not trust a caller-constructed parsed object with different fields/AAD.
  const checked=parseBackup(backup.authenticated+cipherLabel+backup.ciphertext);
  if(checked===undefined || checked.salt!==backup.salt || checked.nonce!==backup.nonce) return {ok:false,error:"format"};
  const iv=decodeHex(backup.nonce),ciphertext=decodeHex(backup.ciphertext);
  if(iv===undefined || ciphertext===undefined) return {ok:false,error:"format"};
  const plain=open(derived.seal,iv,ciphertext,encodeUtf8(backup.authenticated));
  if(plain===undefined) return {ok:false,error:"password"};
  const decoded=decodeUtf8(plain);
  for(let i=0;i<plain.length;i++) plain[i]=0;
  if(decoded===undefined || byteLength(decoded)>=8200 || decoded.indexOf("\u0000")>=0) return {ok:false,error:"format"};
  let text=decoded,context="";
  const at=text.indexOf("self_context=");
  if(at>=0) {
    if(at===0 || text.charAt(at-1)!=="\n") return {ok:false,error:"format"};
    let hex=text.slice(at+13);
    if(hex.charAt(hex.length-1)==="\n") hex=hex.slice(0,-1);
    if(!hex.length || hex.length>254) return {ok:false,error:"format"};
    const bytes=decodeHex(hex);if(bytes===undefined) return {ok:false,error:"format"};
    const value=decodeUtf8(bytes);if(value===undefined || !validContext(value)) return {ok:false,error:"format"};
    context=value;text=text.slice(0,at);
  }
  const parsed=readKeys(text,provider);
  return parsed.ok?{ok:true,recovery:{keys:parsed.keys,context}}:parsed;
}
