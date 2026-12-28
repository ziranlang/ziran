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

export function eventConstructors(p: Probes) {
  const { run } = browserProbes(p);
  const audio = `const a=new window.AudioBuffer({length:4,sampleRate:8000}),b=new window.AudioBuffer({length:6,sampleRate:16000});`;
  const blob = `const a=new window.Blob(['abc']),b=new window.Blob(['12345']);`;
  const bytes = `const a=new ArrayBuffer(4),b=new ArrayBuffer(8);`;
  // Each pair supplies independent values for the property and its init dictionary.
  const entries: [string, string, string, Record<string, [string, string]>][] = [
    ["WebGLContextEvent", "", "{}", { statusMessage: [`'lost'`, `'restored'`] }],
    [
      "AnimationPlaybackEvent",
      "",
      "{}",
      { currentTime: ["12.5", "-4.5"], timelineTime: ["null", "-3.25"] }
    ],
    [
      "IDBVersionChangeEvent",
      "",
      "{}",
      { oldVersion: ["4", "21"], newVersion: ["null", "42"] }
    ],
    [
      "BlobEvent",
      blob,
      "{data:a,timecode:2}",
      { data: ["a", "b"], timecode: ["0.125", "1.5"] }
    ],
    [
      "AudioProcessingEvent",
      audio,
      "{inputBuffer:a,outputBuffer:b,playbackTime:1}",
      {
        inputBuffer: ["a", "b"],
        outputBuffer: ["b", "a"],
        playbackTime: ["0.25", "2.5"]
      }
    ],
    [
      "MediaEncryptedEvent",
      bytes,
      "{}",
      { initDataType: [`'webm'`, `'keyids'`], initData: ["a", "b"] }
    ],
    ["RTCDTMFToneChangeEvent", "", "{}", { tone: [`'9'`, `'#'`] }],
    [
      "RTCPeerConnectionIceErrorEvent",
      "",
      `{errorCode:701}`,
      {
        address: [`'192.0.2.1'`, `'192.0.2.5'`],
        port: ["3478", "5349"],
        url: [`'stun:example.org'`, `'stun:example.com'`],
        errorCode: ["701", "403"],
        errorText: [`'reason'`, `'message'`]
      }
    ],
    [
      "SpeechRecognitionErrorEvent",
      "",
      `{error:'network'}`,
      { error: [`'network'`, `'no-speech'`], message: [`'first'`, `'next'`] }
    ],
    [
      "TaskPriorityChangeEvent",
      "",
      `{previousPriority:'background'}`,
      { previousPriority: [`'background'`, `'user-visible'`] }
    ]
  ];
  const invalid = `const attempt=(fn:()=>unknown)=>{
   try{print(fn());}catch(e){print((e as Error).name);}
 };`;
  const edges: Record<string, string> = {
    WebGLContextEvent: `print(new C('x',{statusMessage:42}).statusMessage==='42');`,
    AnimationPlaybackEvent: `attempt(()=>new C('x',{currentTime:Infinity}).currentTime);
    attempt(()=>new C('x',{timelineTime:42n}).timelineTime);`,
    IDBVersionChangeEvent: `print(new C('x',{oldVersion:3.75,newVersion:NaN}).oldVersion,new C('x',{newVersion:NaN}).newVersion);
    attempt(()=>new C('x',{newVersion:1n}).newVersion);`,
    BlobEvent: `attempt(()=>new C('x',{}));
    attempt(()=>new C('x',{data:{}}));
    attempt(()=>new C('x',{data:a,timecode:Infinity}).timecode);
    print(Number.isNaN(new C('x',{data:a}).timecode));`,
    AudioProcessingEvent: `attempt(()=>new C('x',{inputBuffer:a,outputBuffer:b}));
    attempt(()=>new C('x',{inputBuffer:a,outputBuffer:{},playbackTime:1}));
    attempt(()=>new C('x',{inputBuffer:a,outputBuffer:b,playbackTime:NaN}));`,
    MediaEncryptedEvent: `print(new C('x').initData);
    attempt(()=>new C('x',{initData:new Uint8Array(4)}));`,
    RTCDTMFToneChangeEvent: `const tone=new C('custom',{bubbles:true,cancelable:true,composed:true,tone:7});
    print(tone.type,tone.tone==='7',tone.bubbles,tone.cancelable,tone.composed);`,
    RTCPeerConnectionIceErrorEvent: `attempt(()=>new C('x',{}));
    const code=new C('x',{errorCode:65537,port:-1});
    print(code.errorCode,code.port);`,
    SpeechRecognitionErrorEvent: `print(new C('x',{}).error==='',new C('x',{error:'other'}).error);`,
    TaskPriorityChangeEvent: `attempt(()=>new C('x',{}));
    attempt(()=>new C('x',{previousPriority:'invalid'}));`
  };
  for (const [name, setup, base, fields] of entries) {
    const create = `new window.${name}('sample',init)`;
    const initial = setup + `const init:${name}Init=${base};`;
    const made = initial + `const e=${create};`;
    run(
      name,
      made +
        `print(e.type,e instanceof window.${name},e instanceof window.Event,e.isTrusted);` +
        invalid +
        `const C=window.${name} as any;` +
        edges[name]
    );
    run(
      name + ".prototype",
      made +
        `print(Object.getPrototypeOf(e)===window.${name}.prototype,Object.getPrototypeOf(window.${name}.prototype)===window.Event.prototype);`
    );
    for (const [key, [first, second]] of Object.entries(fields)) {
      const ref = first === "a" || first === "b";
      const observe = (which: string, v: string) =>
        ref ? `${which}.${key}===${v}` : `${which}.${key}`;
      run(
        name + "." + key,
        made +
          `init.${key}=${second};
      const other=${create};
      print(${observe("e", first)},${observe("other", second)},Object.hasOwn(e,'${key}'));`
      );
      run(
        name + "Init." + key,
        initial +
          `init.${key}=${first};
      const e=${create};
      init.${key}=${second};
      const other=${create};
      print(${observe("e", first)},${observe("other", second)},e.${key}===other.${key});`
      );
    }
  }
}
