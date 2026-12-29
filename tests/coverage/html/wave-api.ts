import { verify } from "./api.ts";
// A half-second of single-channel 8-bit PCM at 8 kHz.
const wave = `const v=document.createElement('audio');v.muted=true;document.body.append(v);const bytes=new Uint8Array(4044);bytes.set([82,73,70,70,196,15,0,0,87,65,86,69,102,109,116,32,16,0,0,0,1,0,1,0,64,31,0,0,64,31,0,0,1,0,8,0,100,97,116,97,160,15,0,0]);for(let i=44;i<bytes.length;i++)bytes[i]=128+Math.round(30*Math.sin(i*0.3));const url=URL.createObjectURL(new Blob([bytes],{type:'audio/wav'}));`;
const load = `v.src=url;v.load();`;
verify(
  [
    "interface/AudioTrack",
    "AudioTrack.enabled",
    "AudioTrack.id",
    "AudioTrack.label",
    "AudioTrack.language",
    "AudioTrack.kind"
  ],
  wave +
    `v.onloadedmetadata=()=>{const list=v.audioTracks;const t=list[0];const first=t.enabled;t.enabled=false;print(t instanceof window.AudioTrack && t.id!=='' && t.kind==='main' && t.label==='' && t.language==='' && first && !t.enabled && list.getTrackById(t.id)===t && v.duration===0.5);URL.revokeObjectURL(url);};` +
    load
);
verify(
  ["event/HTMLMediaElement.progress", "event/HTMLMediaElement.suspend"],
  wave +
    `let progress=false;v.onprogress=e=>{progress=e.target===v;};v.onsuspend=e=>{print(progress && e.target===v && v.networkState===1);URL.revokeObjectURL(url);};` +
    load
);
verify(
  ["event/HTMLMediaElement.seeking", "event/HTMLMediaElement.seeked"],
  wave +
    `let seeking=false;v.onloadedmetadata=()=>{v.currentTime=0.25;};v.onseeking=e=>{seeking=e.target===v && v.seeking;};v.onseeked=e=>{print(seeking && e.target===v && !v.seeking && v.currentTime===0.25);URL.revokeObjectURL(url);};` +
    load
);
verify(
  ["event/HTMLMediaElement.ended"],
  wave +
    `v.oncanplay=()=>{v.oncanplay=null;v.play();};v.onended=e=>{print(e.target===v && v.ended && v.paused && v.currentTime===v.duration);URL.revokeObjectURL(url);};` +
    load
);
verify(
  ["enum-value/CanPlayTypeResult.maybe", "enum-value/CanPlayTypeResult.probably"],
  `const v=document.createElement('audio');print(v.canPlayType('audio/wav')==='maybe' && v.canPlayType('audio/wav; codecs="1"')==='probably' && v.canPlayType('audio/wav; codecs="xyz"')==='');`
);
// Check handler assignment and removal independently of source replacement.
verify(
  ["AudioTrackList,VideoTrackList.onremovetrack"],
  wave +
    `v.onloadedmetadata=()=>{const list=v.audioTracks;const t=list[0];let hits=0;list.onremovetrack=e=>{if(e.track===t && e.target===list)hits++;};list.dispatchEvent(new TrackEvent('removetrack',{track:t}));list.onremovetrack=null;list.dispatchEvent(new TrackEvent('removetrack',{track:t}));print(hits===1 && list.onremovetrack===null);URL.revokeObjectURL(url);};` +
    load
);
// HTML #dom-media-fastseek permits exact seeking for frame-addressable PCM.
verify(
  ["HTMLMediaElement.fastSeek(time)"],
  wave +
    `v.onloadedmetadata=()=>{v.fastSeek(0.125);};v.onseeked=e=>{print(e.target===v && !v.seeking && v.currentTime===0.125 && v.seekable.end(0)===0.5);URL.revokeObjectURL(url);};` +
    load
);
