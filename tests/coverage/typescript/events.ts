import type { Probes } from "./probes.ts";

export function eventValues(p: Probes) {
  eventContracts(p);
  function example(name: string, body: string) {
    p.run(name, body);
    p.programs[p.programs.length - 1].browser = true;
  }
  const modifiers = { altKey: true, ctrlKey: true, shiftKey: true, metaKey: true };
  const data = {
    AnimationEvent: {
      animationName: "slide",
      elapsedTime: 1.25,
      pseudoElement: "::before"
    },
    ClipboardEvent: { clipboardData: null },
    CompositionEvent: { data: "ñ" },
    DragEvent: { dataTransfer: null },
    ErrorEvent: {
      colno: 4,
      lineno: 9,
      message: "failure",
      filename: "app.ts",
      error: "reason"
    },
    FocusEvent: { relatedTarget: null },
    InputEvent: {
      data: "á",
      dataTransfer: null,
      inputType: "insertText",
      isComposing: true
    },
    KeyboardEvent: {
      ...modifiers,
      key: "Enter",
      code: "Enter",
      location: 1,
      repeat: true,
      isComposing: true,
      keyCode: 13,
      charCode: 65
    },
    MouseEvent: {
      ...modifiers,
      button: 1,
      buttons: 4,
      clientX: 12,
      clientY: 23,
      screenX: 35,
      screenY: 42,
      movementX: 2,
      movementY: 3,
      relatedTarget: null
    },
    PointerEvent: {
      pointerId: 23,
      pointerType: "pen",
      width: 12,
      height: 19,
      pressure: 0.5,
      tangentialPressure: 0.25,
      isPrimary: true,
      tiltX: 5,
      tiltY: 12,
      twist: 34
    },
    ProgressEvent: { lengthComputable: true, loaded: 15, total: 28 },
    SecurityPolicyViolationEvent: {
      blockedURI: "https://example.com/x",
      documentURI: "https://example.com/",
      lineNumber: 4,
      columnNumber: 9,
      disposition: "report",
      effectiveDirective: "script-src",
      originalPolicy: "script-src 'none'",
      referrer: "https://example.com/a",
      sample: "window.x",
      sourceFile: "demo.js",
      statusCode: 200,
      violatedDirective: "script-src"
    },
    SubmitEvent: { submitter: null },
    ToggleEvent: { oldState: "closed", newState: "open", source: null },
    TouchEvent: { ...modifiers },
    TransitionEvent: {
      elapsedTime: 0.25,
      propertyName: "opacity",
      pseudoElement: "::after"
    },
    UIEvent: { detail: 5, view: null },
    WheelEvent: { deltaX: 2, deltaY: -3, deltaZ: 4, deltaMode: 1 }
  };
  for (const [name, options] of Object.entries(data)) {
    const create = `new ${name}("test",${JSON.stringify(options)})`;
    p.result(name, `${create}.type`, "string", "", "number");
    example(
      name,
      `const event=${create};print(event.type,event instanceof ${name},event instanceof Event);`
    );
    example(
      `${name}.prototype`,
      `print(Object.getPrototypeOf(${create})===${name}.prototype);`
    );
    for (const field of Object.keys(options)) {
      example(`${name}.${field}`, `const event=${create};print(event.${field});`);
      if (!(field in modifiers)) {
        example(
          `${name}Init.${field}`,
          `const init:${name}Init={${field}:${JSON.stringify(Reflect.get(options, field))}};
          const e=new ${name}("test",init);print(init.${field},e.${field});`
        );
      }
    }
  }
  for (const field of ["bubbles", "cancelable", "composed"]) {
    example(
      `EventInit.${field}`,
      `const init:EventInit={${field}:true};print(new Event("test",init).${field},new Event("test").${field});`
    );
  }
  for (const key of "AltGraph CapsLock Fn FnLock Hyper NumLock ScrollLock Super Symbol SymbolLock".split(
    " "
  )) {
    example(
      `EventModifierInit.modifier${key}`,
      `const init:EventModifierInit={modifier${key}:true};print(new KeyboardEvent("keydown",init).getModifierState("${key}"),new KeyboardEvent("keydown").getModifierState("${key}"));`
    );
  }
  for (const field of Object.keys(modifiers)) {
    example(
      `EventModifierInit.${field}`,
      `const init:EventModifierInit={${field}:true};print(new MouseEvent("click",init).${field},new MouseEvent("click").${field});`
    );
  }
  const form =
    'const form=new FormData();form.append("name","value");const event=new FormDataEvent("formdata",{formData:form});';
  example(
    "FormDataEventInit.formData",
    'const form=new FormData();const init:FormDataEventInit={formData:form};print(new FormDataEvent("formdata",init).formData===form);'
  );
  example("FormDataEvent", form + "print(event.type,event instanceof FormDataEvent);");
  example(
    "FormDataEvent.prototype",
    form + "print(Object.getPrototypeOf(event)===FormDataEvent.prototype);"
  );
  example(
    "FormDataEvent.formData",
    form + 'print(event.formData===form,event.formData.get("name"));'
  );

  // A string key, its class and a real listener must agree. The companion
  // negative check rejects weak event-map entries such as an implicit any.
  const groups = {
    UIEvent: "abort resize",
    AnimationEvent: "animationcancel animationend animationiteration animationstart",
    PointerEvent:
      "auxclick click contextmenu gotpointercapture lostpointercapture pointercancel pointerdown pointerenter pointerleave pointermove pointerout pointerover pointerup",
    InputEvent: "beforeinput input",
    Event:
      "beforematch cancel canplay canplaythrough change close command contextlost contextrestored cuechange durationchange emptied ended invalid load loadeddata loadedmetadata loadstart pause play playing pointerrawupdate ratechange reset scroll scrollend seeked seeking select selectionchange selectstart slotchange stalled suspend timeupdate volumechange waiting webkitanimationend webkitanimationiteration webkitanimationstart webkittransitionend",
    ToggleEvent: "beforetoggle toggle",
    FocusEvent: "blur focus focusin focusout",
    CompositionEvent: "compositionend compositionstart compositionupdate",
    ClipboardEvent: "copy cut paste",
    MouseEvent:
      "dblclick mousedown mouseenter mouseleave mousemove mouseout mouseover mouseup",
    DragEvent: "drag dragend dragenter dragleave dragover dragstart drop",
    ErrorEvent: "error",
    FormDataEvent: "formdata",
    KeyboardEvent: "keydown keypress keyup",
    ProgressEvent: "progress",
    SecurityPolicyViolationEvent: "securitypolicyviolation",
    SubmitEvent: "submit",
    TouchEvent: "touchcancel touchend touchmove touchstart",
    TransitionEvent: "transitioncancel transitionend transitionrun transitionstart",
    WheelEvent: "wheel"
  };
  for (const [type, list] of Object.entries(groups)) {
    for (const name of list.split(" ")) {
      const init = type === "FormDataEvent" ? ",{formData:new FormData()}" : "";
      const feature = `GlobalEventHandlersEventMap.${name}`;
      const mapped = `GlobalEventHandlersEventMap["${name}"]`;
      example(
        feature,
        `const el=document.createElement("div");
      const e:${mapped}=new ${type}("${name}"${init});
      let hits=0;
      el.addEventListener("${name}",(event:${type})=>{hits++;print(event.type,event===e,event instanceof ${type});});
      el.dispatchEvent(e);print(hits);`
      );
      const fields: Record<string, string> = {
        UIEvent: "detail",
        AnimationEvent: "animationName",
        PointerEvent: "pointerId",
        InputEvent: "inputType",
        ToggleEvent: "oldState",
        CompositionEvent: "data",
        MouseEvent: "clientX",
        DragEvent: "clientY",
        ErrorEvent: "filename",
        KeyboardEvent: "key",
        ProgressEvent: "loaded",
        SecurityPolicyViolationEvent: "documentURI",
        TouchEvent: "ctrlKey",
        TransitionEvent: "propertyName",
        WheelEvent: "deltaX"
      };
      const field = fields[type] ?? "type";
      const value = [
        "detail",
        "pointerId",
        "clientX",
        "clientY",
        "loaded",
        "deltaX"
      ].includes(field)
        ? "number"
        : field === "ctrlKey"
          ? "boolean"
          : "string";
      p.result(
        feature,
        `e.${field}`,
        value,
        `e:${mapped}`,
        value === "string" ? "number" : "string"
      );
    }
  }
}

// Check the declared types independently of the browser's input device and
// coordinate system. These contracts make no assumptions about event delivery.
function eventContracts(p: Probes) {
  for (const [owner, fields] of Object.entries({
    UIEvent: "which",
    MouseEvent: "layerX layerY offsetX offsetY pageX pageY x y",
    PointerEvent: "altitudeAngle azimuthAngle persistentDeviceId",
    Touch:
      "clientX clientY force identifier pageX pageY radiusX radiusY rotationAngle screenX screenY"
  })) {
    for (const field of fields.split(" ")) {
      p.result(`${owner}.${field}`, `e.${field}`, "number", `e: ${owner}`, "string");
    }
  }
  for (const [owner, prefix, names] of [
    ["WheelEvent", "DOM_DELTA_", "PIXEL LINE PAGE"],
    ["KeyboardEvent", "DOM_KEY_LOCATION_", "STANDARD LEFT RIGHT NUMPAD"]
  ]) {
    names.split(" ").forEach((name, value) => {
      const key = prefix + name;
      p.result(
        `${owner}.${key}`,
        `e.${key}`,
        String(value),
        `e: ${owner}`,
        String(value + 1)
      );
    });
  }
  for (const owner of ["MouseEvent", "KeyboardEvent"]) {
    p.result(
      `${owner}.getModifierState`,
      'e.getModifierState("Shift")',
      "boolean",
      `e: ${owner}`
    );
  }
  for (const owner of ["Event", "UIEvent", "KeyboardEvent", "CompositionEvent"]) {
    p.result(
      `${owner}.init${owner}`,
      `e.init${owner}("sample", true, false)`,
      "void",
      `e: ${owner}`
    );
  }
  p.result(
    "MouseEvent.initMouseEvent",
    'e.initMouseEvent("click", true, true, view, 1, 0, 0, 5, 7, false, false, false, false, 0, null)',
    "void",
    "e: MouseEvent, view: Window"
  );
  for (const key of ["getCoalescedEvents", "getPredictedEvents"]) {
    p.result(`PointerEvent.${key}`, `e.${key}()`, "PointerEvent[]", "e: PointerEvent");
  }
  p.result(
    "InputEvent.getTargetRanges",
    "e.getTargetRanges()",
    "StaticRange[]",
    "e: InputEvent"
  );
  for (const field of ["touches", "targetTouches", "changedTouches"]) {
    p.field("TouchEventInit", field, "[]", "false");
  }
  p.field("InputEventInit", "targetRanges", "[]", "false");
  p.field("UIEventInit", "which", "13", "false");
  for (const field of ["coalescedEvents", "predictedEvents"]) {
    p.field("PointerEventInit", field, "[]", "false");
  }
  for (const field of ["altitudeAngle", "azimuthAngle"]) {
    p.field("PointerEventInit", field, "0.5", "false");
  }
}
