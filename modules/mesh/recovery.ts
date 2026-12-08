import {readKeys,writeKeys} from "./keys";
import type {AccountKeys,KeyProvider} from "./keys";
import {decodeHex,encodeHex} from "../bytes/hex";
import {byteLength,encodeUtf8,decodeUtf8} from "../text/utf8";

export interface Recovery {keys:AccountKeys;context:string}
export type Recovered={ok:true;recovery:Recovery}|{ok:false;error:string};
function validContext(context:string):boolean {
  if(byteLength(context)>127) return false;
  for(let i=0;i<context.length;i++) {
    const c=context.charCodeAt(i);
    if(c<32 || c===127) return false;
    if(c>=55296 && c<=56319) {if(++i>=context.length || context.charCodeAt(i)<56320 || context.charCodeAt(i)>57343) return false;}
    else if(c>=56320 && c<=57343) return false;
  }
  return true;
}
// Current private device document and sealed-backup plaintext. This is never
// a user-facing export: exported files must go through the encrypted codec.
export function writeRecovery(recovery:Recovery):string|undefined {
  if(!validContext(recovery.context)) return undefined;
  const text=writeKeys(recovery.keys);
  return text===undefined?undefined:text+(recovery.context===""?"":"self_context="+encodeHex(encodeUtf8(recovery.context))+"\n");
}
export function readRecovery(input:string,provider:KeyProvider):Recovered {
  if(byteLength(input)>=8200 || input.indexOf("\u0000")>=0) return {ok:false,error:"format"};
  let text=input,context="";
  const at=text.indexOf("self_context=");
  if(at>=0) {
    if(at===0 || text.charAt(at-1)!=="\n") return {ok:false,error:"format"};
    let hex=text.slice(at+13);
    if(hex.charAt(hex.length-1)==="\n") hex=hex.slice(0,-1);
    if(hex.charAt(hex.length-1)==="\r") hex=hex.slice(0,-1);
    if(!hex.length || hex.length>254) return {ok:false,error:"format"};
    const bytes=decodeHex(hex);if(bytes===undefined) return {ok:false,error:"format"};
    const value=decodeUtf8(bytes);if(value===undefined || !validContext(value)) return {ok:false,error:"format"};
    context=value;text=text.slice(0,at);
  }
  const parsed=readKeys(text,provider);
  return parsed.ok?{ok:true,recovery:{keys:parsed.keys,context}}:parsed;
}
