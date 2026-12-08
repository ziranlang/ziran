import type {Request,Result} from "../http/text";
import {accountIdentity,challengePath,loginBody,prepareLogin,twoFactorCode} from "./auth";
import type {AuthCode,Identity,Signer} from "./auth";
import {acceptLogin} from "./session";
import type {Session} from "./session";
import {nodeOrigin} from "./origin";

export interface Transport {start:(request:Request)=>Result;poll:(id:number)=>Result;cancel:(id:number)=>Result}
export interface LoginOptions {origin:string;identity:Identity;sign:Signer;now:()=>number;twoFactor?:string}
export interface BoundSession {origin:string;accountId:string;clientId:string;value:Session}
export type LoginResult={state:"pending";stage:"challenge"|"login"}|{state:"ready";session:BoundSession}|
  {state:"cancelled"}|{state:"error";code:AuthCode;transport:string};

// One explicit operation. Polling advances it; no timer, retry, redirect,
// account selection or persistence is hidden in this module.
export function startLogin(options:LoginOptions,transport:Transport) {
  const origin=nodeOrigin(options.origin),clock=options.now,twoFactor=options.twoFactor??"";
  const identity:Identity={accountId:options.identity.accountId,publicKey:options.identity.publicKey,
    clientId:options.identity.clientId,restore:options.identity.restore};
  let sign:Signer|undefined=options.sign,id=0,stage:"challenge"|"login"="challenge";
  let final:LoginResult|undefined;
  function fail(code:AuthCode,reason=""):LoginResult {sign=undefined;final={state:"error",code,transport:reason};return final;}
  function send(request:Request) {
    const reply=transport.start(request);
    if(reply.state==="started" && reply.id>=1 && reply.id<=2147483647 && Math.floor(reply.id)===reply.id) id=reply.id;
    else fail(stage==="challenge"?4:6,reply.state==="error"?reply.error:"protocol");
  }
  if(!origin) fail(1);
  else if(!accountIdentity(identity)) fail(2);
  else if(loginBody(identity)===undefined || !twoFactorCode(twoFactor)) fail(3);
  else send({url:origin+challengePath(identity.accountId),method:"GET",headers:[{name:"Accept",value:"application/json"}],
    body:"",timeout:10000,maxBytes:4095});
  function poll():LoginResult {
    if(final!==undefined) return final;
    const reply=transport.poll(id);
    if(reply.state==="pending") return {state:"pending",stage};
    id=0;
    if(reply.state!=="done") return fail(stage==="challenge"?4:6,reply.state==="error"?reply.error:"protocol");
    if(stage==="challenge") {
      if(reply.status!==200) return fail(reply.status===401?7:4);
      if(sign===undefined) return fail(5);
      const prepared=prepareLogin(identity,reply.body,sign,twoFactor);sign=undefined;
      if(!prepared.ok) return fail(prepared.code);
      stage="login";
      send({url:origin+"/api/v1/sync/login",method:"POST",headers:prepared.headers,body:prepared.body,timeout:10000,maxBytes:8191});
      return final??{state:"pending",stage};
    }
    const accepted=acceptLogin(reply.status,reply.body,clock());
    if(accepted.state==="error") return fail(accepted.code);
    final={state:"ready",session:{origin,accountId:identity.accountId,clientId:identity.clientId,value:accepted.session}};
    return final;
  }
  function cancel():LoginResult {
    if(final!==undefined) return final;
    if(id) transport.cancel(id);
    id=0;sign=undefined;final={state:"cancelled"};return final;
  }
  return {poll,cancel};
}
