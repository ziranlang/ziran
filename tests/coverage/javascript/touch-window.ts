import type { secureBrowser } from "./secure-browser.ts";

// Chromium installs touch globals when the browsing context is created. Open
// a new frame after changing the viewport, then rotate that same context.
const start = `const host=window.parent as Window & typeof globalThis;
async function rotate(mode:string){const response=await host.fetch('/probe/touch-'+mode,{method:'POST'});if(response.status!==204)throw Error(await response.text());if(mode!=='done')await new Promise<void>(resolve=>host.requestAnimationFrame(()=>resolve()));}
await rotate('portrait');
const frame=host.document.createElement('iframe');host.document.body.appendChild(frame);
try{const child=frame.contentWindow as Window & typeof globalThis;`;
const end = `}finally{frame.remove();await rotate('done');}`;

export function touchWindow({ run }: ReturnType<typeof secureBrowser>) {
  for (const type of ["touchstart", "touchmove", "touchend", "touchcancel"]) {
    const active = type === "touchstart" || type === "touchmove";
    run(
      "on" + type,
      start +
        `
const target=child.document.body;
const point=new child.Touch({identifier:7,target,clientX:42});
const event=new child.TouchEvent('${type}',{bubbles:true,changedTouches:[point],touches:${active ? "[point]" : "[]"}});
let count=0;
print(child.on${type}===null);
child.on${type}=()=>{count+=10;};
child.on${type}=e=>{count++;print(e.type,e.currentTarget===child,e.target===target,e.changedTouches[0]===point,e.changedTouches[0].clientX,e.touches.length);};
target.dispatchEvent(event);child.on${type}=null;target.dispatchEvent(event);print(count);` +
        end
    );
  }
  run(
    "orientation",
    start +
      `const read=child.Function('return orientation');print(read());await rotate('landscape');print(read(),read()===child.screen.orientation.angle);` +
      end
  );
  run(
    "Window.orientation",
    start +
      `print(child.orientation,Reflect.set(child,'orientation',45),child.orientation);await rotate('landscape');print(child.orientation,child.screen.orientation.type);` +
      end
  );
  run(
    "onorientationchange",
    start +
      `let count=0;print(child.onorientationchange===null);
child.onorientationchange=e=>{count++;print(e.type,e.target===child,e.isTrusted,child.orientation);};
await rotate('landscape');child.onorientationchange=null;await rotate('portrait');print(count,child.orientation);` +
      end
  );
}
