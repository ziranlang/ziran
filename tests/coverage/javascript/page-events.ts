import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Build the event directly. No navigation, rejected promise or media fetch is needed.
export function pageEvents(p: Probes) {
  const { run, group } = browserProbes(p);
  const promise = `const promise=Promise.resolve(7);`;
  const track = `const video=document.createElement("video");const track=video.addTextTrack("captions","English","en");`;
  const button = `const source=document.createElement("button");`;
  for (const [name, type, setup, init] of [
    ["CommandEvent", "command", button, '{source,command:"--save"}'],
    [
      "ContentVisibilityAutoStateChangeEvent",
      "contentvisibilityautostatechange",
      "",
      "{skipped:true}"
    ],
    [
      "PromiseRejectionEvent",
      "unhandledrejection",
      promise,
      '{promise,reason:"cancel"}'
    ],
    ["TrackEvent", "addtrack", track, "{track}"],
    ["PageRevealEvent", "pagereveal", "", "{}"],
    ["PageSwapEvent", "pageswap", "", "{}"]
  ]) {
    const make = setup + `const e=new window.${name}("${type}",${init});`;
    run(
      name,
      make + `print(e.type,e instanceof window.${name},e instanceof window.Event);`
    );
    run(
      `${name}.prototype`,
      make + `print(Object.getPrototypeOf(e)===window.${name}.prototype);`
    );
  }
  group("CommandEvent", button, {
    command: `print(new window.CommandEvent("command").command==="",new window.CommandEvent("command",{command:"--save"}).command);`,
    source: `const e=new window.CommandEvent("command",{source});print(e.source===source,new window.CommandEvent("command").source);`
  });
  group("CommandEventInit", button, {
    command: `const init:CommandEventInit={command:"--save"};const e=new window.CommandEvent("command",init);init.command="--undo";print(e.command,new window.CommandEvent("command",init).command);`,
    source: `const init:CommandEventInit={source};const e=new window.CommandEvent("command",init);init.source=null;print(e.source===source,new window.CommandEvent("command",init).source);`
  });
  const visibility = (options: string) =>
    `new window.ContentVisibilityAutoStateChangeEvent("contentvisibilityautostatechange",${options})`;
  run(
    "ContentVisibilityAutoStateChangeEvent.skipped",
    `print(${visibility("{}")}.skipped,${visibility("{skipped:true}")}.skipped);`
  );
  run(
    "ContentVisibilityAutoStateChangeEventInit.skipped",
    `const init:ContentVisibilityAutoStateChangeEventInit={skipped:true};
    const e=${visibility("init")};init.skipped=false;print(e.skipped,${visibility("init")}.skipped);`
  );
  group("PromiseRejectionEvent", promise, {
    promise: `const init=Object.freeze({promise});const e=new window.PromiseRejectionEvent("rejectionhandled",init);
      print(e.promise===promise,e.promise===Promise.resolve(7),e.promise===e.promise,Object.hasOwn(e,"promise"));
      const other=new window.PromiseRejectionEvent("rejectionhandled",init);print(e.promise===other.promise);`,
    reason: `const reason={code:4};const e=new window.PromiseRejectionEvent("unhandledrejection",{promise,reason});print(e.reason===reason,new window.PromiseRejectionEvent("rejectionhandled",{promise}).reason);`
  });
  group("PromiseRejectionEventInit", promise, {
    promise: `let current=promise,reads=0,thenReads=0;
      const then=promise.then;Object.defineProperty(promise,"then",{get(){thenReads++;return then;}});
      const init:PromiseRejectionEventInit={get promise(){reads++;return current;}};
      const e=new window.PromiseRejectionEvent("rejectionhandled",init);current=Promise.resolve(9);
      print(e.promise===promise,e.promise===current,reads,thenReads);`,
    reason: `const init:PromiseRejectionEventInit={promise,reason:"timeout"};const e=new window.PromiseRejectionEvent("unhandledrejection",init);init.reason=42;print(e.reason,new window.PromiseRejectionEvent("unhandledrejection",init).reason);`
  });
  run(
    "TrackEvent.track",
    track +
      `const e=new window.TrackEvent("addtrack",{track});print(e.track===track,new window.TrackEvent("removetrack").track);`
  );
  run(
    "TrackEventInit.track",
    track +
      `const init:TrackEventInit={track};const e=new window.TrackEvent("addtrack",init);init.track=null;print(e.track===track,new window.TrackEvent("addtrack",init).track);`
  );
  for (const [name, key] of [
    ["PageRevealEvent", "viewTransition"],
    ["PageSwapEvent", "activation"],
    ["PageSwapEvent", "viewTransition"]
  ]) {
    run(
      `${name}.${key}`,
      `const e=new window.${name}("test");print(e.${key},"${key}" in e,Object.hasOwn(e,"${key}"));`
    );
    run(
      `${name}Init.${key}`,
      `let reads=0;const init:${name}Init={get ${key}(){reads++;return null;}};
      const e=new window.${name}("test",init);print(reads,e.${key});`
    );
  }

  for (const [name, setup, types] of [
    ["TextTrack", track + `const target=track;`, "cuechange"],
    ["TextTrackCue", `const target=new window.VTTCue(0,1,"cue");`, "enter exit"],
    [
      "Element",
      `const target=document.createElement("div");`,
      "fullscreenchange fullscreenerror"
    ],
    [
      "HTMLMediaElement",
      `const target=document.createElement("video");`,
      "waitingforkey"
    ]
  ]) {
    for (const type of types.split(" ")) {
      const dispatch = `target.dispatchEvent(new Event("${type}"));`;
      run(
        `${name}EventMap.${type}`,
        setup +
          `let calls=0;target.addEventListener("${type}",(e:${name}EventMap["${type}"])=>{
        calls++;print(e.type,e.target===target,e.currentTarget===target);},{once:true});${dispatch}${dispatch}print(calls);`
      );
      if (name !== "Element") {
        run(
          `${name}.on${type}`,
          setup +
            `let calls=0;target.on${type}=e=>{calls++;print(e.type,e.target===target);};
          ${dispatch}target.on${type}=null;${dispatch}print(calls);`
        );
      }
    }
  }
}
