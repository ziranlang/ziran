import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Compare relationships within the live page, independent of its screen size,
// clock, history depth and the address of the reference harness.
export function pageGlobals(p: Probes) {
  const { run, group } = browserProbes(p);
  const frame = `const frame=document.createElement("iframe");document.body.appendChild(frame);const child=frame.contentWindow!;`;
  run(
    "window",
    frame + `print(window===globalThis,window===document.defaultView,window===child);`
  );
  run("self", frame + `print(self===window,self===child.self,child.self===child);`);
  run(
    "parent",
    frame + `print(parent===window.parent,child.parent===window,child.parent===child);`
  );
  run("top", frame + `print(top===window.top,child.top===top,child===top);`);
  run(
    "frameElement",
    frame +
      `print(globalThis.frameElement===window.frameElement,child.frameElement===frame,globalThis.frameElement===frame);`
  );
  run(
    "frames",
    frame +
      `print(frames===window,frames[0]===child,frames.length);frame.remove();print(frames.length);`
  );
  run(
    "length",
    frame +
      `print(globalThis.length,child.length);frame.remove();print(globalThis.length);`
  );
  run(
    "closed",
    frame + `print(globalThis.closed,child.closed);frame.remove();print(child.closed);`
  );
  run(
    "document",
    frame +
      `print(document.body.ownerDocument===document,document===child.document,document.defaultView===window);`
  );
  run(
    "location",
    frame +
      `print(location===document.location,location===child.location,location.href===document.URL);`
  );
  run(
    "history",
    frame + `print(history===window.history,history===child.history,history.length>0);`
  );
  run(
    "navigator",
    frame +
      `print(navigator===window.navigator,navigator===child.navigator,typeof navigator.userAgent);`
  );
  run(
    "clientInformation",
    frame +
      `print(globalThis.clientInformation===navigator,globalThis.clientInformation===child.navigator);`
  );
  for (const key of ["name", "status"]) {
    run(
      key,
      frame +
        `window.${key}="outer";child.${key}="inner";print(Reflect.get(globalThis,"${key}"),child.${key});window.${key}="";print(Reflect.get(globalThis,"${key}")==="");`
    );
  }
  for (const key of [
    "locationbar",
    "menubar",
    "personalbar",
    "scrollbars",
    "statusbar",
    "toolbar"
  ]) {
    run(
      key,
      frame +
        `const bar=globalThis.${key};print(typeof bar.visible,bar===window.${key},bar===child.${key});`
    );
  }
  for (const axis of ["X", "Y"]) {
    const side = axis === "X" ? "Left" : "Top",
      dimension = axis === "X" ? "Width" : "Height";
    run(
      `screen${axis}`,
      `print(Number.isFinite(globalThis.screen${axis}),globalThis.screen${axis}===window.screen${side});`
    );
    run(
      `screen${side}`,
      `print(Number.isFinite(globalThis.screen${side}),globalThis.screen${side}===window.screen${axis});`
    );
    run(
      `page${axis}Offset`,
      `print(globalThis.page${axis}Offset,globalThis.page${axis}Offset===window.scroll${axis});`
    );
    run(
      `scroll${axis}`,
      `print(scroll${axis},scroll${axis}===window.page${axis}Offset);`
    );
    run(
      `inner${dimension}`,
      `print(inner${dimension}>0,inner${dimension}===Math.round(window.visualViewport!.${dimension.toLowerCase()}));`
    );
    run(
      `outer${dimension}`,
      `print(globalThis.outer${dimension}>0,Number.isInteger(window.outer${dimension}));`
    );
  }
  run(
    "devicePixelRatio",
    `print(devicePixelRatio>0,devicePixelRatio===window.devicePixelRatio);`
  );
  const scrollable = `const box=document.createElement("div");box.style.height="4000px";document.body.appendChild(box);`;
  for (const method of ["scroll", "scrollTo", "scrollBy"]) {
    const body =
      scrollable +
      `window.scrollTo(0,20);globalThis.${method}({top:15});print(window.scrollY);globalThis.${method}(0,5);print(window.scrollY);`;
    run(method, body);
    run(
      "Window." + method,
      scrollable +
        `const win:Window=window;win.scrollTo(0,25);win.${method}(0,-10);print(win.pageYOffset);win.${method}({top:32});print(win.pageYOffset);`
    );
  }
  run(
    "getComputedStyle",
    `const e=document.createElement("div");document.body.appendChild(e);e.style.width="26px";const style=getComputedStyle(e);print(style.width);e.style.width="39px";print(style.width);`
  );
  run(
    "getSelection",
    `const t=document.createTextNode("hello");document.body.appendChild(t);const s=getSelection()!;s.setBaseAndExtent(t,1,t,4);print(s===document.getSelection(),s.toString());`
  );
  run(
    "matchMedia",
    `print(matchMedia("all").matches,matchMedia("not all").matches,matchMedia("all")===window.matchMedia("all"));`
  );
  run(
    "event",
    `const e=new Event("probe");window.addEventListener("probe",()=>print(globalThis.event===e));window.dispatchEvent(e);print(globalThis.event===undefined);`
  );
  run(
    "addEventListener",
    `let n=0;const fn=()=>{n++;};addEventListener("probe",fn);addEventListener("probe",fn);window.dispatchEvent(new Event("probe"));print(n);`
  );
  run(
    "removeEventListener",
    `let n=0;const fn=()=>{n++;};window.addEventListener("probe",fn);window.dispatchEvent(new Event("probe"));removeEventListener("probe",fn);window.dispatchEvent(new Event("probe"));print(n);`
  );
  run(
    "dispatchEvent",
    `window.addEventListener("probe",e=>e.preventDefault());print(dispatchEvent(new Event("probe",{cancelable:true})),dispatchEvent(new Event("probe")));`
  );
  run(
    "isSecureContext",
    `print(isSecureContext,isSecureContext===window.isSecureContext);`
  );
  run(
    "crossOriginIsolated",
    `print(crossOriginIsolated,crossOriginIsolated===window.crossOriginIsolated);`
  );
  run(
    "performance",
    `const before=performance.now();print(performance===window.performance,performance.now()>=before);`
  );
  run(
    "customElements",
    frame +
      `print(customElements===window.customElements,customElements===child.customElements,customElements.get("x-unknown")===undefined);`
  );
  const setup = `const span=document.createElement("span");span.style.cssText="position:absolute;left:20px;top:30px;font:20px/28px monospace";
    span.textContent="ABC";document.body.appendChild(span);const r=document.createRange();r.selectNodeContents(span);
    const rect=r.getClientRects()[0],y=rect.top+rect.height/2;const point=document.caretPositionFromPoint(rect.right-1,y)!;`;
  run(
    "CaretPosition",
    setup +
      `print(point instanceof window.CaretPosition,r instanceof window.CaretPosition);`
  );
  run(
    "CaretPosition.prototype",
    setup + `print(Object.getPrototypeOf(point)===window.CaretPosition.prototype);`
  );
  group("CaretPosition", setup, {
    offset: `print(point.offset,document.caretPositionFromPoint(rect.left+1,y)!.offset);`,
    offsetNode: `print(point.offsetNode===span.firstChild,point.offsetNode===span);`,
    getClientRect: `const caret=point.getClientRect()!;print(caret.height>0,Math.abs(caret.left-rect.right)<1);`
  });
  group("Document", setup, {
    caretPositionFromPoint: `print(point.offset,point.offsetNode===span.firstChild,document.caretPositionFromPoint(-1,0)===null);`,
    caretRangeFromPoint: `const hit=document.caretRangeFromPoint(rect.right-1,y)!;print(hit.collapsed,hit.startContainer===span.firstChild,hit.startOffset,document.caretRangeFromPoint(-1,0)===null);`
  });
}
