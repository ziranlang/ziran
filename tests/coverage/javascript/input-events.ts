import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function inputEvents(p: Probes) {
  const { run, group } = browserProbes(p);
  const target = `const target=document.createElement("div");`;
  const first = target + `const a=new window.Touch({identifier:7,target});`;
  run(
    "Touch",
    first + `print(a instanceof window.Touch,a.identifier,a.target===target);`
  );
  group("Touch", first, {
    prototype: `print(Object.getPrototypeOf(a)===window.Touch.prototype);`,
    identifier: `print(a.identifier,new window.Touch({identifier:19,target}).identifier);`,
    target: `const other=document.createElement("div");print(a.target===target,a.target===other);`
  });
  const options =
    target +
    `const init:TouchInit={identifier:7,target};const a=new window.Touch(init);`;
  group("TouchInit", options, {
    identifier: `init.identifier=13;print(a.identifier,new window.Touch(init).identifier);`,
    target: `init.target=document.createElement("span");print(a.target===target,new window.Touch(init).target===init.target);`
  });
  for (const [key, value] of Object.entries({
    screenX: 21,
    screenY: 34,
    clientX: -3,
    clientY: 8,
    pageX: 24,
    pageY: 40,
    radiusX: 3.5,
    radiusY: 5.25,
    rotationAngle: 45,
    force: 0.25
  })) {
    run(
      `Touch.${key}`,
      first +
        `const b=new window.Touch({identifier:8,target,${key}:${value}});print(a.${key},b.${key});`
    );
    run(
      `TouchInit.${key}`,
      target +
        `const init:TouchInit={identifier:7,target,${key}:${value}};
      const a=new window.Touch(init);delete init.${key};print(a.${key},new window.Touch(init).${key});`
    );
  }

  const pair = first + `const b=new window.Touch({identifier:12,target});`;
  const list =
    pair + `const list=new window.TouchEvent("touchstart",{touches:[a,b]}).touches;`;
  run(
    "TouchList",
    list + `print(list instanceof window.TouchList,list[0]===a,list[1]===b);`
  );
  group("TouchList", list, {
    prototype: `print(Object.getPrototypeOf(list)===window.TouchList.prototype);`,
    length: `print(list.length,new window.TouchEvent("touchend").touches.length);`,
    item: `print(list.item(0)===a,list.item(1)===b,list.item(2));`,
    "[Symbol.iterator]": `const it=list[Symbol.iterator]();print(it.next().value===a,it.next().value===b,it.next().done);`
  });
  for (const key of ["touches", "targetTouches", "changedTouches"]) {
    run(
      `TouchEvent.${key}`,
      pair +
        `const e=new window.TouchEvent("touchmove",{${key}:[b,a]});
      print(new window.TouchEvent("touchmove").${key}.length,e.${key}.length,e.${key}[0]===b,e.${key}[1]===a);`
    );
    run(
      `TouchEventInit.${key}`,
      pair +
        `const points=[a,b];const init:TouchEventInit={${key}:points};
      const e=new window.TouchEvent("touchmove",init);points.pop();
      print(e.${key}.length,e.${key}.item(1)===b,new window.TouchEvent("touchmove",init).${key}.length);`
    );
  }

  const text = `const e=document.createEvent("TextEvent");`;
  run(
    "TextEvent",
    text + `print(e instanceof window.TextEvent,e instanceof window.UIEvent);`
  );
  group("TextEvent", text, {
    prototype: `print(Object.getPrototypeOf(e)===window.TextEvent.prototype);`,
    data: `print(e.data);e.initTextEvent("textInput",true,false,window,"café");print(e.data);`,
    initTextEvent: `e.initTextEvent("textInput",true,true,window,"edited");print(e.type,e.bubbles,e.cancelable,e.view===window,e.data);`
  });
  run(
    "CompositionEvent.initCompositionEvent",
    `const e=new window.CompositionEvent("start");
    e.initCompositionEvent("compositionend",true,false,window,"é");print(e.type,e.bubbles,e.cancelable,e.data);`
  );
  run(
    "KeyboardEvent.initKeyboardEvent",
    `const e=new window.KeyboardEvent("start");
    e.initKeyboardEvent("keydown",true,true,window,"Shift",1,true,false,true,false);
    print(e.type,e.bubbles,e.cancelable,e.location,e.ctrlKey,e.altKey,e.shiftKey,e.metaKey);`
  );
  run(
    "UIEvent.initUIEvent",
    `const e=new window.UIEvent("start");e.initUIEvent("change",false,true,window,7);
    print(e.type,e.bubbles,e.cancelable,e.view===window,e.detail);`
  );
  run(
    "UIEvent.which",
    `const e:UIEvent=new window.KeyboardEvent("keydown",{keyCode:65});
    print(new window.UIEvent("test").which,e.which);`
  );
  for (const key of ["DOM_DELTA_PIXEL", "DOM_DELTA_LINE", "DOM_DELTA_PAGE"]) {
    run(
      `WheelEvent.${key}`,
      `const e=new window.WheelEvent("wheel",{deltaMode:window.WheelEvent.${key},deltaY:3});
      print(e.${key},e.deltaMode,e.deltaY);`
    );
  }
  const unload = `const e=document.createEvent("BeforeUnloadEvent");`;
  run(
    "BeforeUnloadEvent",
    unload + `print(e instanceof window.BeforeUnloadEvent,e instanceof window.Event);`
  );
  group("BeforeUnloadEvent", unload, {
    prototype: `print(Object.getPrototypeOf(e)===window.BeforeUnloadEvent.prototype);`,
    returnValue: `print(e.returnValue==="");e.returnValue="edited";print(e.returnValue,e.defaultPrevented);`
  });
  run(
    "PointerEvent.persistentDeviceId",
    `const e=new window.PointerEvent("pointermove",{pointerId:27,pointerType:"pen"});
    print(e.pointerId,e.persistentDeviceId);`
  );
  for (const key of ["altitudeAngle", "azimuthAngle"]) {
    run(
      `PointerEvent.${key}`,
      `const e=new window.PointerEvent("pointermove",{${key}:0.5});print(e.${key});`
    );
    run(
      `PointerEventInit.${key}`,
      `const init:PointerEventInit={${key}:0.5};const e=new window.PointerEvent("pointermove",init);
      init.${key}=1;print(e.${key},new window.PointerEvent("pointermove",init).${key});`
    );
  }

  const pointers = `const a=new window.PointerEvent("pointermove",{pointerId:12,clientX:3});
    const b=new window.PointerEvent("pointermove",{pointerId:12,clientX:7});`;
  run(
    "PointerEvent.getPredictedEvents",
    pointers +
      `const e=new window.PointerEvent("pointermove",{predictedEvents:[a,b]});
    const samples=e.getPredictedEvents();print(samples.length,samples[0]===a,samples[1]===b);
    samples.pop();print(e.getPredictedEvents().length,a.getPredictedEvents().length);`
  );
  run(
    "PointerEventInit.predictedEvents",
    pointers +
      `const points=[b,a];const init:PointerEventInit={predictedEvents:points};
    const e=new window.PointerEvent("pointermove",init);points.shift();
    print(e.getPredictedEvents().length,e.getPredictedEvents()[0]===b,new window.PointerEvent("pointermove",init).getPredictedEvents().length);`
  );
  const range = `const text=document.createTextNode("abcd");
    const span=new window.StaticRange({startContainer:text,startOffset:1,endContainer:text,endOffset:3});`;
  run(
    "InputEvent.getTargetRanges",
    range +
      `const e=new window.InputEvent("beforeinput",{targetRanges:[span]});
    const ranges=e.getTargetRanges();print(ranges.length,ranges[0]===span,ranges[0].startContainer===text,ranges[0].startOffset,ranges[0].endOffset);
    const before=ranges.pop()!;text.insertData(0,"xyz");
    const after=e.getTargetRanges()[0];print(before===after,before.startOffset,after.startOffset,after.endOffset);
    text.addEventListener("beforeinput",()=>print(e.getTargetRanges().length));
    text.dispatchEvent(e);print(e.getTargetRanges().length);`
  );
  run(
    "InputEventInit.targetRanges",
    range +
      `const spans=[span];const init:InputEventInit={targetRanges:spans};
    const e=new window.InputEvent("beforeinput",init);spans.pop();
    print(e.getTargetRanges().length,new window.InputEvent("beforeinput",init).getTargetRanges().length);`
  );
}
