import { verify } from "./api.ts";

const v = `const v=document.createElement('video');`;
const live =
  v +
  `v.muted=true;document.body.append(v);const c=document.createElement('canvas');c.width=16;c.height=12;const ctx=c.getContext('2d');const stream=c.captureStream(0);const t=stream.getVideoTracks()[0];`;

function events(names: string[], body: string) {
  verify(
    names.map((s) => "event/HTMLMediaElement." + s),
    v + body
  );
}

events(
  ["volumechange", "ratechange"],
  `let volume=0;let rate=0;let sync=true;v.onvolumechange=e=>{if(!sync && !e.bubbles)volume++;};v.onratechange=e=>{if(!sync && !e.bubbles)rate++;};v.volume=0.5;v.volume=0.5;v.muted=true;v.playbackRate=1.5;v.playbackRate=1.5;sync=false;setTimeout(()=>print(volume===2 && rate===1),60);`
);
verify(
  [
    "HTMLMediaElement.play()",
    "HTMLMediaElement.pause()",
    "event/HTMLMediaElement.play",
    "event/HTMLMediaElement.waiting",
    "event/HTMLMediaElement.pause",
    "event/HTMLMediaElement.timeupdate"
  ],
  v +
    `let log='';for(const s of ['play','pause','waiting','timeupdate'])v.addEventListener(s,()=>{log+=s;});const p=v.play();const started=!v.paused;v.pause();p.catch(e=>{setTimeout(()=>print(started && v.paused && e.name==='AbortError' && log==='playwaitingtimeupdatepause'),30);});`
);
verify(
  [
    "typedef/MediaProvider",
    ...[
      "loadedmetadata",
      "durationchange",
      "resize",
      "loadeddata",
      "canplay",
      "canplaythrough",
      "playing"
    ].map((s) => "event/HTMLMediaElement." + s)
  ],
  live +
    `const names=['loadedmetadata','durationchange','resize','loadeddata','canplay','canplaythrough','playing'];const seen=[''];for(const name of names)v.addEventListener(name,e=>{if(e.target===v)seen.push(e.type);});v.srcObject=stream;v.play().then(()=>{setTimeout(()=>{print(v.srcObject===stream && v.videoWidth===16 && v.videoHeight===12 && names.every(s=>seen.includes(s)) && seen.indexOf('loadedmetadata')<seen.indexOf('loadeddata') && seen.indexOf('canplay')<seen.indexOf('playing'));v.pause();t.stop();},60);});ctx.fillRect(0,0,16,12);t.requestFrame();`
);
verify(
  [
    "interface/MediaError",
    "MediaError.code",
    "MediaError.message",
    ...["ABORTED", "NETWORK", "DECODE", "SRC_NOT_SUPPORTED"].map(
      (x) => "const/MediaError.MEDIA_ERR_" + x
    ),
    "event/HTMLMediaElement.error",
    "event/HTMLMediaElement.loadstart"
  ],
  v +
    `let began=false;v.onloadstart=()=>{began=true;};v.onerror=e=>{const err=v.error;print(began && e.target===v && err instanceof window.MediaError && err.message.length>0 && err.code===4 && err.MEDIA_ERR_ABORTED===1 && window.MediaError.MEDIA_ERR_NETWORK===2 && window.MediaError.MEDIA_ERR_DECODE===3 && window.MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED===4);};v.src='data:application/octet-stream,not-media';v.load();`
);
verify(
  ["event/HTMLSourceElement.error"],
  v +
    `const s=document.createElement('source');s.type='application/octet-stream';s.src='data:application/octet-stream,x';s.onerror=e=>print(e.target===s && v.error===null);v.append(s);v.load();`
);
verify(
  [
    "TextTrackList.onaddtrack",
    "event/AudioTrackList,VideoTrackList,TextTrackList.addtrack"
  ],
  v +
    `const list=v.textTracks;let sync=true;list.onaddtrack=e=>print(!sync && e.target===list && e.track===track && list[0]===track);const track=v.addTextTrack('captions');sync=false;`
);
verify(
  [
    "TextTrackList.onchange",
    "event/AudioTrackList,VideoTrackList,TextTrackList.change"
  ],
  v +
    `const list=v.textTracks;const track=v.addTextTrack('captions');list.onchange=e=>{list.onchange=null;print(e.target===list && track.mode==='showing');};track.mode='showing';`
);
verify(
  [
    "TextTrackList.onremovetrack",
    "event/AudioTrackList,VideoTrackList,TextTrackList.removetrack"
  ],
  v +
    `const list=v.textTracks;const el=document.createElement('track');v.append(el);const track=el.track;list.onremovetrack=e=>print(e.target===list && e.track===track && list.length===0);el.remove();`
);

verify(
  ["event/HTMLMediaElement.abort", "event/HTMLMediaElement.emptied"],
  live +
    `let aborted=false;v.srcObject=stream;v.play().then(()=>{v.onabort=e=>{aborted=e.target===v;};v.onemptied=e=>{print(aborted && e.target===v);t.stop();};v.srcObject=null;});ctx.fillRect(0,0,16,12);t.requestFrame();`
);

verify(
  [
    "interface/VideoTrackList",
    "HTMLMediaElement.videoTracks",
    "VideoTrackList.length",
    "VideoTrackList.selectedIndex",
    "VideoTrackList.getTrackById(id)",
    "interface/VideoTrack",
    "VideoTrack.id",
    "VideoTrack.label",
    "VideoTrack.kind",
    "VideoTrack.language",
    "VideoTrack.selected"
  ],
  live +
    `const list=v.videoTracks;const initial=list.length===0 && list.selectedIndex===-1;v.srcObject=stream;v.play().then(()=>{const x=list[0];print(initial && v.videoTracks===list && list instanceof window.VideoTrackList && x instanceof window.VideoTrack && list.length===1 && list.selectedIndex===0 && list.getTrackById(t.id)===x && list.getTrackById('bad')===null && x.id===t.id && x.label===t.label && x.kind==='main' && x.language==='' && x.selected);t.stop();});ctx.fillRect(0,0,16,12);t.requestFrame();`
);
verify(
  [
    "interface/AudioTrackList",
    "HTMLMediaElement.audioTracks",
    "AudioTrackList.length",
    "AudioTrackList.getTrackById(id)"
  ],
  v +
    `print(v.audioTracks instanceof window.AudioTrackList && v.audioTracks.length===0 && v.audioTracks.getTrackById('missing')===null);`
);
verify(
  [
    "AudioTrackList,VideoTrackList.onaddtrack",
    "AudioTrackList,VideoTrackList.onchange"
  ],
  live +
    `const list=v.videoTracks;let added=false,changed=false;list.onaddtrack=e=>{added=e.track===list[0] && e.target===list;};list.onchange=e=>{changed=e.target===list;};v.srcObject=stream;v.play().then(()=>{list[0].selected=false;setTimeout(()=>{print(added && changed && list.selectedIndex===-1 && !list[0].selected && t.enabled);v.srcObject=null;t.stop();},80);});ctx.fillRect(0,0,16,12);t.requestFrame();`
);
verify(
  ["event/HTMLTrackElement.load"],
  v +
    `const a=document.createElement('track');a.kind='captions';const text='WEBVTT example\\r\\n\\r\\nNOTE ignored\\n\\nfirst\\r\\n00:00.500 --> 01:00.250\\r\\nhello\\r\\nworld\\r\\n\\r\\n00:96.123 --> 00:10.250\\nwrong\\n\\n01:00:02.000 --> 01:00:14.000\\nend\\n';a.src='data:text/vtt,'+encodeURIComponent(text);a.onload=e=>{const cues=a.track.cues;print(e.target===a && a.readyState===2 && cues.length===2 && cues[0].id==='first' && cues[0].text==='hello\\nworld' && cues[0].startTime===0.5 && cues[0].endTime===60.25 && cues[1].startTime===3602 && cues[1].text==='end');};v.append(a);a.track.mode='hidden';`
);
verify(
  ["event/HTMLTrackElement.error"],
  v +
    `const a=document.createElement('track');a.src='data:text/vtt,bad';a.onerror=e=>print(e.target===a && a.readyState===3);v.append(a);a.track.mode='hidden';`
);
verify(
  [
    "TextTrack.oncuechange",
    "TextTrackCue.onenter",
    "TextTrackCue.onexit",
    "event/TextTrackCue.enter",
    "event/TextTrackCue.exit",
    "event/TextTrack,HTMLTrackElement.cuechange"
  ],
  live +
    `const track=v.addTextTrack('captions','en');track.mode='showing';let entered=false,changed=false,exited=false;const cue=new VTTCue(0.08,0.34,'hello');cue.onenter=e=>{entered=e.target===cue;};cue.onexit=e=>{exited=e.target===cue;};track.oncuechange=e=>{if(e.target===track && track.activeCues.length===1)changed=true;};track.addCue(cue);v.srcObject=stream;v.play().then(()=>{let i=0;const timer=setInterval(()=>{ctx.fillRect(0,0,1,1);t.requestFrame();if(++i===20){clearInterval(timer);print(entered && changed && exited && track.activeCues.length===0 && v.currentTime>0.34);t.stop();}},50);});ctx.fillRect(0,0,16,12);t.requestFrame();`
);
