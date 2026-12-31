import type { secureBrowser } from "./secure-browser.ts";
// The activation belongs to the top-level loopback document in both runners.
const start = `const host=window.parent as Window & typeof globalThis;const doc=host.document;const canvas=doc.createElement('canvas');canvas.width=160;canvas.height=90;const ctx=canvas.getContext('2d')!;const stream=canvas.captureStream(20);const video=doc.createElement('video');video.muted=true;video.playsInline=true;video.srcObject=stream;doc.body.appendChild(video);const timer=host.setInterval(()=>{ctx.fillStyle='red';ctx.fillRect(0,0,160,90);},40);try{await video.play();
video.tabIndex=0;video.focus();
const activated=new Promise<void>(resolve=>video.addEventListener('keydown',()=>resolve(),{once:true}));
const response=await host.fetch('/probe/keydown',{method:'POST'});
if(response.status!==204)throw Error(await response.text());
await activated;const entered=new Promise<PictureInPictureEvent>(resolve=>video.addEventListener('enterpictureinpicture',resolve,{once:true}));const pip=await video.requestPictureInPicture();const event=await entered;`;
const end = `}finally{try{if(doc.pictureInPictureElement===video)await doc.exitPictureInPicture();}finally{host.clearInterval(timer);video.pause();video.srcObject=null;video.remove();stream.getTracks()[0].stop();}}`;
const listen = `let calls=0;const handler=(e:Event)=>{if(e.target===pip)calls++;};`;
const fire = `pip.dispatchEvent(new host.Event('resize'));print(calls);`;

export function presentationWindow({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "PictureInPictureEvent.pictureInPictureWindow",
    start +
      `print(event.isTrusted,event.pictureInPictureWindow===pip,doc.pictureInPictureElement===video);` +
      end
  );
  group(
    "PictureInPictureWindow",
    start,
    {
      "": `print(pip instanceof host.PictureInPictureWindow,pip instanceof host.EventTarget);`,
      prototype: `print(Object.getPrototypeOf(pip)===host.PictureInPictureWindow.prototype,pip.constructor===host.PictureInPictureWindow);`,
      width: `print(pip.width>0,pip.width===event.pictureInPictureWindow.width);`,
      height: `print(pip.height>0,pip.height===event.pictureInPictureWindow.height);`,
      addEventListener:
        listen + `pip.addEventListener('resize',handler,{once:true});` + fire + fire,
      removeEventListener:
        listen +
        `pip.addEventListener('resize',handler);pip.removeEventListener('resize',handler);` +
        fire,
      onresize: listen + `pip.onresize=handler;` + fire + `pip.onresize=null;` + fire
    },
    end
  );
  run(
    "PictureInPictureWindowEventMap.resize",
    start +
      `pip.addEventListener('resize',(e:PictureInPictureWindowEventMap['resize'])=>print(e.type,e.target===pip,e.isTrusted),{once:true});pip.dispatchEvent(new host.Event('resize'));` +
      end
  );
}
