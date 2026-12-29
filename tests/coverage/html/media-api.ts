import { verify } from "./api.ts";

const video = 'const v=document.createElement("video");';

function media(names: string[], body: string) {
  verify(
    names.map((n) =>
      n.includes(".") || n.includes("/") ? n : `HTMLMediaElement.${n}`
    ),
    video + body
  );
}

for (const [type, tag, names] of [
  [
    "HTMLMediaElement",
    "video",
    "HAVE_NOTHING HAVE_METADATA HAVE_CURRENT_DATA HAVE_FUTURE_DATA HAVE_ENOUGH_DATA"
  ],
  [
    "HTMLMediaElement",
    "audio",
    "NETWORK_EMPTY NETWORK_IDLE NETWORK_LOADING NETWORK_NO_SOURCE"
  ],
  ["HTMLTrackElement", "track", "NONE LOADING LOADED ERROR"]
]) {
  for (const [index, key] of names.split(" ").entries()) {
    verify(
      [`const/${type}.${key}`],
      `const el=document.createElement("${tag}");print(window.${type}.${key}===${index} && el.${key}===${index});`
    );
  }
}
media(
  [
    "interface/HTMLMediaElement",
    "networkState",
    "readyState",
    "paused",
    "ended",
    "seeking",
    "duration",
    "error",
    "currentSrc",
    "srcObject",
    "HTMLVideoElement.videoWidth",
    "HTMLVideoElement.videoHeight"
  ],
  `print(v.networkState===v.NETWORK_EMPTY && v.readyState===v.HAVE_NOTHING && v.paused && !v.ended && !v.seeking && Number.isNaN(v.duration) && v.error===null && v.currentSrc==="" && v.srcObject===null && v.videoWidth===0 && v.videoHeight===0);`
);
media(
  ["load()", "playbackRate", "defaultPlaybackRate", "currentTime"],
  `v.defaultPlaybackRate=1.5;v.playbackRate=2;v.currentTime=3;const before=v.playbackRate===2 && v.currentTime===3;v.load();print(before && v.playbackRate===1.5 && v.defaultPlaybackRate===1.5);`
);
media(
  ["volume", "muted", "preservesPitch"],
  `v.volume=0.25;v.muted=true;v.preservesPitch=false;let rejected=false;try{v.volume=2;}catch(e){rejected=e instanceof DOMException && e.name==="IndexSizeError";}print(rejected && v.volume===0.25 && v.muted && !v.preservesPitch);`
);
media(
  ["preload"],
  `v.preload="metadata";const first=v.getAttribute("preload")==="metadata";v.setAttribute("preload", "none");print(first && v.preload==="none");`
);
media(
  ["canPlayType(type)", "enum/CanPlayTypeResult"],
  `print(v.canPlayType("application/octet-stream")==="" && v.canPlayType("video/not-a-codec")==="");`
);
media(
  [
    "buffered",
    "played",
    "seekable",
    "interface/TimeRanges",
    "TimeRanges.length",
    "TimeRanges.start(index)",
    "TimeRanges.end(index)"
  ],
  `const ranges=v.buffered;let errors=0;try{ranges.start(0);}catch(e){if(e instanceof DOMException && e.name==="IndexSizeError")errors++;}try{ranges.end(0);}catch(e){if(e instanceof DOMException && e.name==="IndexSizeError")errors++;}print(errors===2 && ranges!==v.buffered && ranges.length===0 && v.played.length===0 && v.seekable.length===0);`
);
media(
  [
    "addTextTrack(kind, label, language)",
    "textTracks",
    "interface/TextTrackList",
    "TextTrackList.length",
    "interface/TextTrack",
    "TextTrack.kind",
    "TextTrack.label",
    "TextTrack.language",
    "enum/TextTrackKind"
  ],
  `const tracks=v.textTracks;const t=v.addTextTrack("captions","French","fr");print(tracks.length===1 && tracks[0]===t && t.kind==="captions" && t.label==="French" && t.language==="fr");`
);
media(
  [
    "HTMLTrackElement.track",
    "HTMLTrackElement.readyState",
    "TextTrack.id",
    "TextTrackList.getTrackById(id)"
  ],
  `const el=document.createElement("track");el.id="sub";v.append(el);print(el.readyState===el.NONE && el.track.id==="sub" && v.textTracks.getTrackById("sub")===el.track && v.textTracks.getTrackById("absent")===null);`
);
const track = 'const t=v.addTextTrack("captions");';
media(
  [
    "TextTrack.mode",
    "enum/TextTrackMode",
    ...["disabled", "hidden", "showing"].map((m) => `enum-value/TextTrackMode.${m}`),
    "TextTrack.activeCues",
    "TextTrack.cues"
  ],
  track +
    `t.mode="disabled";const off=t.mode==="disabled" && t.cues===null && t.activeCues===null;t.mode="hidden";const hidden=t.mode==="hidden" && t.cues.length===0;t.mode="showing";print(off && hidden && t.mode==="showing" && t.activeCues.length===0);`
);
media(
  [
    "TextTrack.addCue(cue)",
    "TextTrack.removeCue(cue)",
    "interface/TextTrackCue",
    "interface/TextTrackCueList",
    "TextTrackCueList.length",
    "TextTrackCueList.getCueById(id)",
    "TextTrackCue.id",
    "TextTrackCue.startTime",
    "TextTrackCue.endTime",
    "TextTrackCue.track",
    "TextTrackCue.pauseOnExit"
  ],
  track +
    `const cue=new VTTCue(1,3,"text");cue.id="one";cue.pauseOnExit=true;const list=t.cues;t.addCue(cue);const added=list.length===1 && list.getCueById("one")===cue && cue.track===t && cue.id==="one" && cue.startTime===1 && cue.endTime===3 && cue.pauseOnExit;t.removeCue(cue);print(added && list.length===0 && cue.track===null);`
);
