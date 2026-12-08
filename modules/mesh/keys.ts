import {decodeHex,encodeHex,isHex} from "../bytes/hex";
import {digestSha256} from "../crypto/sha256";
import {equalIgnoringCase} from "../text/ascii";
import {byteLength} from "../text/utf8";
import type {Generated,PublicKey,Signature,Verified,Failure} from "../mldsa44/keys";
import type {Signer} from "./auth";

export interface AccountKeys {accountId:string;publicKey:string;privateKey:string}
export interface KeyProvider {
  generate:()=>Generated;
  publicKey:(privateKey:string)=>PublicKey;
  sign:(privateKey:string,message:string)=>Signature;
  verify:(publicKey:string,message:string,signature:string)=>Verified;
}
export type KeysResult={ok:true;keys:AccountKeys}|Failure;
export function publicId(publicKey:string):string|undefined {
  if(!isHex(publicKey,2624)) return undefined;
  const bytes=decodeHex(publicKey);
  if(bytes===undefined) return undefined;
  const digest=digestSha256(bytes);return digest===undefined?undefined:encodeHex(digest);
}
function lower(text:string):string {
  let value="";
  for(let i=0;i<text.length;i++) {
    const c=text.charCodeAt(i);value+=String.fromCharCode(c>=65 && c<=70?c+32:c);
  }
  return value;
}
export function validate(keys:AccountKeys,provider:KeyProvider):KeysResult {
  if(!isHex(keys.accountId,64) || !isHex(keys.privateKey,5120)) return {ok:false,error:"key"};
  const id=publicId(keys.publicKey);
  if(id===undefined || !equalIgnoringCase(id,keys.accountId)) return {ok:false,error:"key"};
  const derived=provider.publicKey(keys.privateKey);
  if(!derived.ok) return derived;
  if(!equalIgnoringCase(derived.publicKey,keys.publicKey)) return {ok:false,error:"key"};
  const message="account-key-v1\n"+id+"\n"+lower(keys.publicKey)+"\n";
  const signed=provider.sign(keys.privateKey,message);if(!signed.ok) return signed;
  const proof=provider.verify(keys.publicKey,message,signed.signature);if(!proof.ok) return proof;
  return proof.valid?{ok:true,keys:{accountId:id,publicKey:lower(keys.publicKey),privateKey:lower(keys.privateKey)}}:{ok:false,error:"key"};
}
export function createKeys(provider:KeyProvider):KeysResult {
  const result=provider.generate();if(!result.ok) return result;
  const id=publicId(result.keys.publicKey);if(id===undefined) return {ok:false,error:"key"};
  return validate({accountId:id,publicKey:result.keys.publicKey,privateKey:result.keys.privateKey},provider);
}
export function readKeys(text:string,provider:KeyProvider):KeysResult {
  if(byteLength(text)>=8200 || text.indexOf("\u0000")>=0) return {ok:false,error:"format"};
  const body=text.charCodeAt(0)===65279?text.slice(1):text,lines:string[]=[];
  let start=0;
  while(start<=body.length) {
    const end=body.indexOf("\n",start);lines.push(body.slice(start,end<0?body.length:end));
    if(end<0) break;start=end+1;
  }
  if(lines.length!==5 && !(lines.length===6 && lines[5]==="")) return {ok:false,error:"format"};
  for(let i=0;i<5;i++) if(lines[i].charAt(lines[i].length-1)==="\r") lines[i]=lines[i].slice(0,-1);
  if(lines[0]!=="account-key-v1" || lines[1]!=="algorithm=ML-DSA-44" ||
     lines[2].slice(0,10)!=="public_id=" || lines[3].slice(0,11)!=="public_key=" ||
     lines[4].slice(0,12)!=="private_key=") return {ok:false,error:"format"};
  return validate({accountId:lines[2].slice(10),publicKey:lines[3].slice(11),privateKey:lines[4].slice(12)},provider);
}
export function writeKeys(keys:AccountKeys):string|undefined {
  const id=publicId(keys.publicKey);
  if(id===undefined || !equalIgnoringCase(id,keys.accountId) || !isHex(keys.privateKey,5120)) return undefined;
  return "account-key-v1\nalgorithm=ML-DSA-44\npublic_id="+id+"\npublic_key="+lower(keys.publicKey)+"\nprivate_key="+lower(keys.privateKey)+"\n";
}
export function accountSigner(keys:AccountKeys,provider:KeyProvider):Signer {
  const privateKey=keys.privateKey,sign=provider.sign;
  return message=>{const result=sign(privateKey,message);return result.ok?result.signature:undefined;};
}
