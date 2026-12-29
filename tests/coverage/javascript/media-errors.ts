import type { browserProbes } from "./browser.ts";
// Let the media element report a real unsupported source, without media devices or network I/O.
export function mediaErrors({ run }: ReturnType<typeof browserProbes>) {
  const start = `const video=document.createElement('video');const error=await new Promise<MediaError>((resolve,reject)=>{const timer=window.setTimeout(()=>reject(Error('missing media error')),5000);video.onerror=()=>{window.clearTimeout(timer);resolve(video.error!);};video.src='data:text/plain,unsupported';video.load();});`;
  for (const [name, check] of Object.entries({
    MediaError: `print(error instanceof window.MediaError,error===video.error,video.networkState===video.NETWORK_NO_SOURCE);`,
    "MediaError.prototype": `print(Object.getPrototypeOf(error)===window.MediaError.prototype,error.constructor===window.MediaError);`,
    "MediaError.code": `print(error.code,error.code===error.MEDIA_ERR_SRC_NOT_SUPPORTED);video.removeAttribute('src');video.load();print(video.error===null,error.code);`,
    "MediaError.message": `print(typeof error.message,error.message.length>0,Reflect.set(error,'message','changed'),error.message!=='changed');`
  })) {
    run(name, start + check, true);
  }
  for (const key of [
    "MEDIA_ERR_ABORTED",
    "MEDIA_ERR_NETWORK",
    "MEDIA_ERR_DECODE",
    "MEDIA_ERR_SRC_NOT_SUPPORTED"
  ]) {
    run(
      "MediaError." + key,
      start +
        `print(error.${key},error.${key}===window.MediaError.${key},error.code===error.${key},Reflect.set(error,'${key}',0));`,
      true
    );
  }
}
