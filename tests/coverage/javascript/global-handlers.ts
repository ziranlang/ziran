import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Exercise the page's global object independently of element handlers. Use
// synthetic events so no navigation, device input or network is involved.
// Chromium exposes clipboard handlers on elements only. Touch and sensor
// handlers also need a different reference environment.
const types = `abort afterprint animationcancel animationend animationiteration
animationstart auxclick beforeinput beforematch beforeprint beforetoggle
beforeunload blur cancel canplay canplaythrough change click close command
contextlost contextmenu contextrestored cuechange dblclick drag dragend
dragenter dragleave dragover dragstart drop durationchange emptied ended error
focus formdata gamepadconnected gamepaddisconnected gotpointercapture hashchange
input invalid keydown keypress keyup languagechange load loadeddata loadedmetadata
loadstart lostpointercapture message messageerror mousedown mouseenter mouseleave
mousemove mouseout mouseover mouseup offline online pagehide pagereveal pageshow
pageswap pause play playing pointercancel pointerdown pointerenter
pointerleave pointermove pointerout pointerover pointerup popstate progress
ratechange rejectionhandled reset resize scroll scrollend securitypolicyviolation
seeked seeking select selectionchange selectstart slotchange stalled storage submit
suspend timeupdate toggle transitioncancel transitionend transitionrun
transitionstart unhandledrejection unload volumechange waiting webkitAnimationEnd
webkitAnimationIteration webkitAnimationStart webkitTransitionEnd wheel`.split(/\s+/);

export function globalHandlers(p: Probes) {
  const { run } = browserProbes(p);
  for (const type of types) {
    const key = `on${type.toLowerCase()}`;
    const binding = ["click", "pageshow", "webkitAnimationStart", "wheel"].includes(
      type
    )
      ? `print(${key}===null);${key}=listener;window.dispatchEvent(ev);print(hits,window.${key}===listener);
        {const ${key}="local";print(${key},window.${key}===listener);}
        ${key}=null;print(window.${key}===null);`
      : "";
    run(
      key,
      `let hits=0;const ev=new Event("${type}");
      const listener=(event:Event|string)=>{hits++;print(event===ev,ev.currentTarget===window);};
      globalThis.${key}=()=>{hits+=10;};globalThis.${key}=listener;
      print(window.${key}===listener);window.dispatchEvent(ev);print(hits);
      globalThis.${key}=null;window.dispatchEvent(ev);print(hits,window.${key}===null);${binding}`
    );
  }
}
