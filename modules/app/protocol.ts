// Optional application lifecycle messages. Rendering and services stay with
// the embedding host; identification does not prepare or open the app.
export const protocol=0x41505031,minimumApi=1;
export const modes={identify:1,frame:2,command:3,save:4,back:5};
export interface Identity {id:string;name:string;icon:string;}
export interface Request {mode:number;language?:string;command?:string;}
export interface Response {code:number;reply?:string;identity?:Identity;minimumApi?:number;}
export interface Application {
  identity:Identity;
  locale?:(language:string)=>void;
  frame:()=>string|undefined;
  save:()=>boolean;
  back:()=>boolean;
  command:(command:string)=>string;
}
export function dispatch(app:Application,request:Request):Response {
  if(request.mode===modes.identify) return {code:protocol,identity:app.identity,minimumApi};
  if(request.language!==undefined && app.locale) app.locale(request.language);
  let reply:string|undefined;
  if(request.mode===modes.frame) reply=app.frame();
  else if(request.mode===modes.save) reply=app.save()?"saved":"failed";
  else if(request.mode===modes.back) reply=app.back()?"handled":"unhandled";
  else if(request.mode===modes.command) reply=app.command(request.command || "");
  return {code:0,reply};
}
