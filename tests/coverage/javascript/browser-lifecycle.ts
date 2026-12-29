import type { browserProbes } from "./browser.ts";

export function browserLifecycle({ run }: ReturnType<typeof browserProbes>) {
  run(
    "OffscreenCanvas.convertToBlob",
    `const c=new window.OffscreenCanvas(3,2);const ctx=c.getContext('2d')!;ctx.fillStyle='red';ctx.fillRect(0,0,3,2);const blob=await c.convertToBlob();const image=await createImageBitmap(blob);print(blob.type,image.width,image.height);image.close();c.width=0;try{await c.convertToBlob();}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "ImageBitmapRenderingContextSettings.alpha",
    `const canvas=document.createElement('canvas');let reads=0;const settings:ImageBitmapRenderingContextSettings={get alpha(){reads++;return false;}};const b=canvas.getContext('bitmaprenderer',settings)!;const c=new window.OffscreenCanvas(2,2);c.getContext('2d')!.fillRect(0,0,2,2);const image=c.transferToImageBitmap();b.transferFromImageBitmap(image);print(reads,b.canvas===canvas,image.width);`
  );
  run(
    "Notification.requestPermission",
    `const N=window.Notification;const result=await N.requestPermission();print(result,N.permission===result);`,
    true
  );
  run(
    "Location.reload",
    `const frame=document.createElement('iframe');document.body.appendChild(frame);const loc=frame.contentWindow!.location;frame.remove();const before=document.URL;print(loc.reload(),before===document.URL,frame.isConnected);`
  );
}
