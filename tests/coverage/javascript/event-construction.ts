import type { browserProbes } from "./browser.ts";
// A synthetic event is allowed to carry no recognition results or attached gamepad.
export function eventConstruction({ run }: ReturnType<typeof browserProbes>) {
  for (const [name, type, key, extra] of [
    ["SpeechRecognitionEvent", "result", "results", "resultIndex:7"],
    ["GamepadEvent", "gamepadconnected", "gamepad", ""]
  ]) {
    const start = `const C=window.${name};const e=Reflect.construct(C,['${type}',{${extra}}]);`;
    run(
      name,
      start +
        `const target=new EventTarget();target.addEventListener(e.type,event=>print(event===e,event instanceof C,event.type,event.isTrusted));target.dispatchEvent(e);`
    );
    run(
      name + ".prototype",
      start +
        `print(Object.getPrototypeOf(e)===C.prototype,e.constructor===C,e instanceof Event);`
    );
    run(
      name + "." + key,
      start + `print(e.${key}===null,Reflect.set(e,'${key}',{}),e.${key}===null);`
    );
    run(
      name + "Init." + key,
      `let reads=0;const C=window.${name};const init={get ${key}(){reads++;return null;}};const e=Reflect.construct(C,['${type}',init]);print(reads,e.${key}===null);try{Reflect.construct(C,['${type}',{${key}:{}}]);}catch(error){print((error as Error).name);}`
    );
  }
  run(
    "SpeechRecognitionEvent.resultIndex",
    `const C=window.SpeechRecognitionEvent;print(Reflect.construct(C,['result',{}]).resultIndex,Reflect.construct(C,['result',{resultIndex:42}]).resultIndex);`
  );
  run(
    "SpeechRecognitionEventInit.resultIndex",
    `let reads=0;const init={get resultIndex(){reads++;return 5.75;}};const e=Reflect.construct(window.SpeechRecognitionEvent,['result',init]);print(reads,e.resultIndex);for(const resultIndex of [-1,4294967297,NaN])print(Reflect.construct(window.SpeechRecognitionEvent,['result',{resultIndex}]).resultIndex);`
  );
  for (const [name, key, type] of [
    ["PictureInPictureEvent", "pictureInPictureWindow", "enterpictureinpicture"],
    ["NavigationCurrentEntryChangeEvent", "from", "currententrychange"],
    ["NavigateEvent", "destination", "navigate"]
  ]) {
    const ctor = `const C=window.${name};print(typeof C,C.prototype instanceof Event);`;
    run(
      name,
      ctor +
        `for(const args of [['${type}'],['${type}',{}]]){try{Reflect.construct(C,args);}catch(error){print((error as Error).name);}}`
    );
    run(
      name + "Init." + key,
      ctor +
        `let reads=0;const init={get ${key}(){reads++;return null;}};try{Reflect.construct(C,['${type}',init]);}catch(error){print(reads,(error as Error).name);}`
    );
  }
}
