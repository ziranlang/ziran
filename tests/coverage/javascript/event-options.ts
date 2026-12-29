import type { browserProbes } from "./browser.ts";

export function eventOptions({ run }: ReturnType<typeof browserProbes>) {
  run(
    "NavigateEventInit.canIntercept",
    `const keys:string[]=[];const init={get canIntercept(){keys.push('canIntercept');return true;},get destination(){keys.push('destination');return null;}};try{Reflect.construct(window.NavigateEvent,['navigate',init]);}catch(e){print(keys.join(','),(e as Error).name);}`
  );

  for (const [name, field] of [
    ["NavigateEvent", "destination"],
    ["PictureInPictureEvent", "pictureInPictureWindow"],
    ["NavigationCurrentEntryChangeEvent", "from"]
  ]) {
    run(
      name + ".prototype",
      `const C=window.${name};const proto=C.prototype;const descriptor=Object.getOwnPropertyDescriptor(proto,'${field}')!;print(Object.getPrototypeOf(proto)===window.Event.prototype,proto.constructor===C,typeof descriptor.get,descriptor.set===undefined);try{descriptor.get!.call(new Event('probe'));}catch(e){print((e as Error).name);}`
    );
  }
}
