import {parseJson} from "ziran";
import {isObject} from "../json/json";
import {byteLength} from "../text/utf8";
import type {AuthCode} from "./auth";

export interface Session {
  token:string;alias:string;aliasKnown:boolean;picture:number;pictureKnown:boolean;
  expiresIn:number;serverTime:number;loginTime:number;expiresAt:number;
}
export type AcceptedLogin={state:"ready";session:Session}|{state:"error";code:AuthCode};
function integer(value:unknown):value is number {
  return typeof value==="number" && value>=0 && value<=9007199254740991 && Math.floor(value)===value;
}
function tokenText(value:unknown):value is string {
  if(typeof value!=="string" || !value.length || value.length>=4096) return false;
  for(let i=0;i<value.length;i++) {
    const c=value.charCodeAt(i);if(c<33 || c>=127 || c===92) return false;
  }
  return true;
}
export function acceptLogin(status:number,response:string,now:number):AcceptedLogin {
  if(byteLength(response)>=8192) return {state:"error",code:3};
  const decoded=parseJson(response),value=decoded.ok && isObject(decoded.value)?decoded.value:undefined;
  if(status===401) return {state:"error",code:value!==undefined && value.error==="2fa_required"?8:7};
  if(status<200 || status>=300) return {state:"error",code:6};
  if(!value || !tokenText(value.auth_token) || !integer(now)) return {state:"error",code:3};
  const lifetime=integer(value.expires_in_seconds)?value.expires_in_seconds:3600;
  const serverTime=integer(value.server_time)?value.server_time:0;
  const aliasKnown=typeof value.account_alias==="string" && value.account_alias.indexOf("\u0000")<0 && byteLength(value.account_alias)<40;
  const pictureKnown=integer(value.profile_icon) && value.profile_icon<=2147483647;
  return {state:"ready",session:{token:value.auth_token,alias:aliasKnown?value.account_alias as string:"",aliasKnown,
    picture:pictureKnown?value.profile_icon as number:0,pictureKnown,expiresIn:lifetime,serverTime,loginTime:now,
    expiresAt:lifetime>30 && lifetime<=9007199254740991-now?now+lifetime-30:now}};
}
export function sessionValid(session:Session,now:number):boolean {
  return integer(now) && now>=session.loginTime && tokenText(session.token) && session.expiresAt>now;
}
