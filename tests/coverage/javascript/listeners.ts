import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Dispatch synthetic events only. There is no navigation, permission prompt,
// hardware input or dependency on the host's orientation or network state.
export function listeners(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const el=document.createElement("div");document.body.appendChild(el);`;
  const listen = `let hits=0;
    const fn=(event:Event)=>{ hits++; print(event.type,event.target===target,event.currentTarget===target); };`;
  const send = 'target.dispatchEvent(new Event("observe"));print(hits);';
  for (const [name, target] of Object.entries({
    Window: "window",
    WindowEventHandlers: "window",
    GlobalEventHandlers: "el",
    HTMLMediaElement: 'document.createElement("video")',
    HTMLTableHeaderCellElement: 'document.createElement("th")',
    HTMLTableDataCellElement: 'document.createElement("td")'
  })) {
    const init =
      setup +
      `const target:${name} & EventTarget=${target};` +
      listen +
      `target.addEventListener("observe",fn);`;
    run(
      name + ".addEventListener",
      init + 'target.addEventListener("observe",fn);' + send
    );
    run(
      name + ".removeEventListener",
      init + send + 'target.removeEventListener("observe",fn);' + send
    );
  }
  const event =
    'const ev=new Event("edit",{bubbles:true,cancelable:true});let n=0;const fn=()=>{n++;ev.preventDefault();};';
  run(
    "AddEventListenerOptions.once",
    setup +
      event +
      'el.addEventListener("edit",fn,{once:true});el.dispatchEvent(ev);el.dispatchEvent(ev);print(n);'
  );
  run(
    "AddEventListenerOptions.passive",
    setup +
      event +
      'el.addEventListener("edit",fn,{passive:true});print(el.dispatchEvent(ev),ev.defaultPrevented,n);'
  );
  run(
    "AddEventListenerOptions.signal",
    setup +
      event +
      'const ctrl=new AbortController();el.addEventListener("edit",fn,{signal:ctrl.signal});el.dispatchEvent(ev);ctrl.abort();el.dispatchEvent(ev);print(n);'
  );
  run(
    "EventListenerOptions.capture",
    setup +
      event +
      'document.body.addEventListener("edit",fn,true);document.body.removeEventListener("edit",fn,{capture:false});el.dispatchEvent(ev);print(n);document.body.removeEventListener("edit",fn,{capture:true});el.dispatchEvent(ev);print(n);'
  );
  const documentEvents =
    "DOMContentLoaded fullscreenchange fullscreenerror pointerlockchange pointerlockerror readystatechange visibilitychange";
  const windowEvents =
    "devicemotion deviceorientation deviceorientationabsolute DOMContentLoaded gamepadconnected gamepaddisconnected orientationchange";
  const windowHandlers =
    "afterprint beforeprint beforeunload gamepadconnected gamepaddisconnected hashchange languagechange message messageerror offline online pagehide pagereveal pageshow pageswap popstate rejectionhandled storage unhandledrejection unload";
  for (const [owner, names, target] of [
    ["WindowEventHandlers", windowHandlers, "window"],
    ["Window", windowEvents, "window"],
    ["Document", documentEvents, "document"]
  ]) {
    for (const type of names.split(" ")) {
      const start = `const target=${target}, ev=new Event("${type}");let hits=0;
        const fn=(event:Event)=>{hits++;print(event===ev,event.type,event.currentTarget===target);};`;
      const send = "target.dispatchEvent(ev);print(hits);";
      run(
        `${owner}EventMap.${type}`,
        start +
          `target.addEventListener("${type}",fn);` +
          send +
          `target.removeEventListener("${type}",fn);` +
          send
      );
      if (
        type !== "DOMContentLoaded" &&
        !(owner === "Window" && type.startsWith("gamepad"))
      ) {
        run(
          `${owner}.on${type}`,
          start + `target.on${type}=fn;` + send + `target.on${type}=null;` + send
        );
      }
    }
  }
  for (const name of ["fullscreenchange", "fullscreenerror"]) {
    run(
      `Element.on${name}`,
      setup +
        `let n=0;el.on${name}=ev=>{n++;print(ev.type,ev.target===el);};el.dispatchEvent(new Event("${name}"));print(n);`
    );
  }
  for (const field of [
    "layerX",
    "layerY",
    "offsetX",
    "offsetY",
    "pageX",
    "pageY",
    "x",
    "y"
  ]) {
    run(
      `MouseEvent.${field}`,
      setup +
        `el.style.cssText="position:absolute;left:3px;top:7px";el.addEventListener("mousedown",e=>print(e.${field}));el.dispatchEvent(new MouseEvent("mousedown",{clientX:19,clientY:22}));`
    );
  }
  for (const type of ["KeyboardEvent", "MouseEvent"]) {
    run(
      `${type}.getModifierState`,
      `const e=new ${type}("input",{ctrlKey:true,shiftKey:false});print(e.getModifierState("Control"),e.getModifierState("Shift"));`
    );
  }
  run(
    "MouseEvent.initMouseEvent",
    'const e=document.createEvent("MouseEvents");e.initMouseEvent("mousedown",true,true,window,1,12,15,8,9,true,false,false,false,1,null);print(e.type,e.button,e.clientX,e.clientY,e.ctrlKey);'
  );
  for (const key of ["LEFT", "RIGHT", "NUMPAD", "STANDARD"]) {
    const field = "DOM_KEY_LOCATION_" + key;
    run(
      `KeyboardEvent.${field}`,
      `const e=new KeyboardEvent("keydown",{location:KeyboardEvent.${field}});print(e.location,e.${field});`
    );
  }
}

// Deliver events directly so these checks cover listener lifetime and target
// identity without navigating, fetching encrypted media or entering video mode.
export function pageListeners(p: Probes) {
  const { run } = browserProbes(p);
  for (const [owner, target, events] of [
    [
      "Navigation",
      "window.navigation",
      "navigate currententrychange navigatesuccess navigateerror"
    ],
    ["HTMLMediaElement", 'document.createElement("video")', "encrypted"],
    [
      "HTMLVideoElement",
      'document.createElement("video")',
      "enterpictureinpicture leavepictureinpicture"
    ],
    ["Performance", "window.performance", "resourcetimingbufferfull"],
    ["OffscreenCanvas", "new OffscreenCanvas(3,2)", "contextlost contextrestored"]
  ]) {
    const setup = `const target:${owner}=${target};let hits=0;
      const listener=(e:Event)=>{hits++;print(e.type,e.target===target,e.currentTarget===target);};`;
    const names = events.split(" ");
    for (const type of names) {
      const emit = `target.dispatchEvent(new Event('${type}'));print(hits);`;
      run(
        `${owner}.on${type}`,
        setup + `target.on${type}=listener;` + emit + `target.on${type}=null;` + emit
      );
      run(
        `${owner}EventMap.${type}`,
        setup + `target.addEventListener('${type}',listener,{once:true});` + emit + emit
      );
    }
    if (
      owner === "Navigation" ||
      owner === "Performance" ||
      owner === "OffscreenCanvas"
    ) {
      const event = names[0];
      const add = `target.addEventListener('${event}',listener);`;
      const fire = `target.dispatchEvent(new Event('${event}'));print(hits);`;
      run(`${owner}.addEventListener`, setup + add + add + fire);
      run(
        `${owner}.removeEventListener`,
        setup + add + fire + `target.removeEventListener('${event}',listener);` + fire
      );
    }
  }
}
