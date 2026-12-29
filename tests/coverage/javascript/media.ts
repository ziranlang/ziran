import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Leave the media resource empty. Captions are supplied directly as timed cues.
export function media(p: Probes) {
  const { run, group } = browserProbes(p);
  const video = 'const v=document.createElement("video");';
  run(
    "HTMLMediaElement",
    video +
      'print(v instanceof HTMLMediaElement,document.createElement("audio") instanceof HTMLMediaElement);'
  );
  group("HTMLMediaElement", video, {
    prototype: "print(HTMLMediaElement.prototype.isPrototypeOf(v));",
    addTextTrack:
      'const a=v.addTextTrack("captions","en","en-US");print(v.textTracks[0]===a,a.mode,a.kind,a.label,a.language);',
    textTracks:
      'const list=v.textTracks;v.addTextTrack("captions");print(list===v.textTracks,list.length,list[0].kind);',
    buffered: "print(v.buffered.length,v.buffered===v.buffered);",
    canPlayType:
      'print(v.canPlayType("application/octet-stream")==="",v.canPlayType("video/x-unsupported")==="");',
    currentSrc: 'print(v.currentSrc==="",v.hasAttribute("src"));',
    currentTime: "print(v.currentTime);v.currentTime=3.25;print(v.currentTime);",
    crossOrigin:
      'print(v.crossOrigin);v.crossOrigin="use-credentials";print(v.getAttribute("crossorigin"));',
    defaultPlaybackRate:
      "print(v.defaultPlaybackRate);v.defaultPlaybackRate=1.25;print(v.defaultPlaybackRate,v.playbackRate);",
    duration: "print(Number.isNaN(v.duration));",
    ended: "print(v.ended,v.paused);",
    error: "print(v.error);",
    muted: "print(v.muted);v.muted=true;print(v.muted,v.defaultMuted);",
    networkState: "print(v.networkState);",
    readyState: "print(v.readyState);",
    pause: "v.pause();print(v.paused);",
    paused: "print(v.paused);",
    playbackRate: "print(v.playbackRate);v.playbackRate=0.75;print(v.playbackRate);",
    played: "print(v.played.length);",
    seekable: "print(v.seekable.length);",
    seeking: "print(v.seeking);",
    preload:
      'v.preload="metadata";print(v.getAttribute("preload"));v.setAttribute("preload","none");print(v.preload);',
    preservesPitch:
      "print(v.preservesPitch);v.preservesPitch=false;print(v.preservesPitch);",
    volume:
      "print(v.volume);v.volume=0.25;print(v.volume);try{v.volume=1.1}catch(e){print((e as Error).name,v.volume);}"
  });
  run(
    "HTMLMediaElement.load",
    `
    for(const tag of ['audio','video'] as const){
      const e=document.createElement(tag);print(e.networkState,e.readyState);e.currentTime=4;
      print(e.load(),e.paused,e.currentTime,e.networkState,e.error);
      await new Promise(resolve=>setTimeout(resolve,0));print(e.networkState,e.error);
    }`,
    true
  );
  group("HTMLVideoElement", video, {
    videoHeight: "print(v.videoHeight);v.height=40;print(v.videoHeight,v.height);",
    videoWidth: "print(v.videoWidth);v.width=80;print(v.videoWidth,v.width);"
  });
  const element =
    video + 'const el=document.createElement("track");el.id="sub";v.appendChild(el);';
  group("HTMLTrackElement", element, {
    track: "print(el.track===v.textTracks[0],el.track.id);",
    kind: 'print(el.kind);el.kind="captions";print(el.track.kind,el.getAttribute("kind"));',
    readyState: "print(el.readyState);"
  });
  for (const [type, setup, target, constants] of [
    [
      "HTMLMediaElement",
      video,
      "v",
      "HAVE_NOTHING HAVE_METADATA HAVE_CURRENT_DATA HAVE_FUTURE_DATA HAVE_ENOUGH_DATA NETWORK_EMPTY NETWORK_IDLE NETWORK_LOADING NETWORK_NO_SOURCE"
    ],
    ["HTMLTrackElement", element, "el", "NONE LOADING LOADED ERROR"]
  ]) {
    for (const key of constants.split(" ")) {
      run(`${type}.${key}`, setup + `print(${type}.${key},${target}.${key});`);
    }
  }
  const ranges = video + "const ranges=v.seekable;";
  run("TimeRanges", ranges + "print(ranges instanceof TimeRanges,ranges.length);");
  group("TimeRanges", ranges, {
    prototype: "print(Object.getPrototypeOf(ranges)===TimeRanges.prototype);",
    length: "print(ranges.length);",
    start: "try{ranges.start(0)}catch(e){print((e as Error).name);}",
    end: "try{ranges.end(0)}catch(e){print((e as Error).name);}"
  });
  const track = video + 'const t=v.addTextTrack("captions","English","en");';
  const cue = 'const c=new VTTCue(1,3,"hello");';
  const add = track + cue + "t.addCue(c);";
  run("TextTrack", track + "print(t instanceof TextTrack,t===v.textTracks[0]);");
  group("TextTrack", track, {
    prototype: "print(Object.getPrototypeOf(t)===TextTrack.prototype);",
    addCue: cue + "t.addCue(c);print(t.cues!.length,t.cues![0]===c,c.track===t);",
    removeCue:
      cue +
      "t.addCue(c);t.removeCue(c);print(t.cues!.length,c.track);try{t.removeCue(c)}catch(e){print((e as Error).name);}",
    activeCues: cue + "t.addCue(c);print(t.activeCues!.length);",
    cues:
      cue +
      't.addCue(c);t.addCue(new VTTCue(0,1,"a"));print(t.cues!.length,t.cues![1]===c);',
    id: 'print(t.id==="");',
    kind: "print(t.kind);",
    label: "print(t.label);",
    language: "print(t.language);",
    mode: `const cues=t.cues!;t.addCue(new VTTCue(0,2,'keep'));print(t.mode);t.mode="showing";print(t.mode);t.mode="disabled";print(t.cues,t.activeCues);t.mode="hidden";print(t.cues===cues,cues.length);`
    // Chromium lacks inBandMetadataTrackDispatchType. Comparing undefined to
    // an empty string would award a pass to a missing implementation.
  });
  const list = element + "const list=v.textTracks;";
  run(
    "TextTrackList",
    list + "print(list instanceof TextTrackList,list[0]===el.track);"
  );
  group("TextTrackList", list, {
    prototype: "print(Object.getPrototypeOf(list)===TextTrackList.prototype);",
    length: "print(list.length);el.remove();print(list.length);",
    getTrackById:
      'print(list.getTrackById("sub")===el.track,list.getTrackById("none"));',
    "[Symbol.iterator]":
      "const it=list[Symbol.iterator]();print(it.next().value===el.track,it.next().done);"
  });
  const cues = add + "const cues=t.cues!;";
  run(
    "TextTrackCueList",
    cues + "print(cues instanceof TextTrackCueList,cues[0]===c);"
  );
  group("TextTrackCueList", cues, {
    prototype: "print(Object.getPrototypeOf(cues)===TextTrackCueList.prototype);",
    length: "print(cues.length);t.removeCue(c);print(cues.length);",
    getCueById:
      'c.id="first";print(cues.getCueById("first")===c,cues.getCueById("next"));',
    "[Symbol.iterator]":
      "const it=cues[Symbol.iterator]();print(it.next().value===c,it.next().done);"
  });
  run("TextTrackCue", cue + "print(c instanceof TextTrackCue,c.startTime);");
  run("TextTrackCue.track", add + "print(c.track===t);t.removeCue(c);print(c.track);");
  run("VTTCue", cue + "print(c instanceof VTTCue,c.text);");
  run(
    "VTTCue.getCueAsHTML",
    cue +
      `c.text='<v Adam><b>hi &amp; bye</b></v><i>there</i><img src=x>';
       const f=c.getCueAsHTML();print(f.firstChild!.nodeName,f.firstChild!.firstChild!.nodeName,f.textContent,f.querySelector('img')===null);`
  );
  for (const [type, fields] of [
    [
      "TextTrackCue",
      { id: '"cue"', startTime: "0.5", endTime: "4.75", pauseOnExit: "true" }
    ],
    [
      "VTTCue",
      {
        align: '"end"',
        line: "4",
        lineAlign: '"center"',
        position: "55",
        positionAlign: '"line-right"',
        size: "70",
        snapToLines: "false",
        text: '"new"',
        vertical: '"rl"'
      }
    ]
  ] as const) {
    run(`${type}.prototype`, cue + `print(${type}.prototype.isPrototypeOf(c));`);
    for (const [key, value] of Object.entries(fields)) {
      run(`${type}.${key}`, cue + `print(c.${key});c.${key}=${value};print(c.${key});`);
    }
  }
  for (const [type, setup, target] of [
    ["TextTrack", track, "t"],
    ["TextTrackList", list, "list"],
    ["VTTCue", cue, "c"],
    ["TextTrackCue", cue, "c as TextTrackCue"]
  ]) {
    const listen =
      setup +
      `const target=${target};let calls=0;const fn=()=>calls++;target.addEventListener("probe",fn);target.dispatchEvent(new Event("probe"));`;
    run(`${type}.addEventListener`, listen + "print(calls);");
    run(
      `${type}.removeEventListener`,
      listen +
        'target.removeEventListener("probe",fn);target.dispatchEvent(new Event("probe"));print(calls);'
    );
  }
}
