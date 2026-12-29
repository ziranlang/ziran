import type { browserProbes } from "./browser.ts";

const video = `const v=document.createElement('video');`;
const remote = video + `const r=v.remote;`;
const blocked = `v.disableRemotePlayback=true;`;
const rejection = (expr: string) =>
  `try{await ${expr};print('accepted');}catch(e){print((e as Error).name);}`;

export function mediaPlayback({ run, group }: ReturnType<typeof browserProbes>) {
  group("HTMLMediaElement", video, {
    srcObject: `const stream=new window.MediaStream();print(v.srcObject===null);v.srcObject=stream;print(v.srcObject===stream);v.srcObject=null;print(v.srcObject===null);`,
    disableRemotePlayback: `print(v.disableRemotePlayback);v.disableRemotePlayback=true;print(v.hasAttribute('disableremoteplayback'));v.removeAttribute('disableremoteplayback');print(v.disableRemotePlayback);`,
    remote: `print(v.remote===v.remote,v.remote instanceof window.RemotePlayback,v.remote!==document.createElement('video').remote);`
  });
  run(
    "HTMLMediaElement.play",
    video +
      `v.muted=true;const pending=v.play();v.load();` +
      rejection("pending") +
      `print(v.paused,v.readyState);`,
    true
  );
  run(
    "RemotePlayback",
    remote +
      `print(r instanceof window.EventTarget,Object.prototype.toString.call(r));try{Reflect.construct(window.RemotePlayback,[]);}catch(e){print((e as Error).name);}`
  );
  group("RemotePlayback", remote, {
    prototype: `print(Object.getPrototypeOf(r)===window.RemotePlayback.prototype,Object.getPrototypeOf(window.RemotePlayback.prototype)===window.EventTarget.prototype);`,
    state: `print(r.state,Reflect.set(r,'state','connecting'),r.state);`,
    addEventListener: `let n=0;const f=()=>n++;r.addEventListener('connect',f);r.addEventListener('connect',f);r.dispatchEvent(new window.Event('connect'));print(n);`,
    removeEventListener: `let n=0;const f=()=>n++;r.addEventListener('disconnect',f);r.dispatchEvent(new window.Event('disconnect'));r.removeEventListener('disconnect',f);r.dispatchEvent(new window.Event('disconnect'));print(n);`
  });
  // Exercise rejection before any device discovery or external playback request.
  for (const [name, expr] of [
    ["prompt", "r.prompt()"],
    ["watchAvailability", "r.watchAvailability(()=>{})"],
    ["cancelWatchAvailability", "r.cancelWatchAvailability(123)"]
  ]) {
    run(
      "RemotePlayback." + name,
      remote + blocked + rejection(expr) + `print(r.state);`,
      true
    );
  }
  for (const type of ["connect", "connecting", "disconnect"]) {
    const fire = `r.dispatchEvent(new window.Event('${type}'));`;
    run(
      "RemotePlayback.on" + type,
      remote +
        `let n=0;r.on${type}=e=>{if(e.target===r)n++;};${fire}r.on${type}=null;${fire}print(n);`
    );
    run(
      "RemotePlaybackEventMap." + type,
      remote +
        `r.addEventListener('${type}',(e:RemotePlaybackEventMap['${type}'])=>print(e.type,e.target===r,e.bubbles),{once:true});${fire}`
    );
  }
  const tracks =
    video +
    `const list=v.textTracks;const track=v.addTextTrack('captions','test','en');`;
  for (const type of ["addtrack", "removetrack", "change"]) {
    const fire =
      type === "change"
        ? `list.dispatchEvent(new window.Event('change'));`
        : `list.dispatchEvent(new window.TrackEvent('${type}',{track}));`;
    run(
      "TextTrackList.on" + type,
      tracks +
        `let n=0;list.on${type}=e=>{if(e.target===list)n++;};${fire}list.on${type}=null;${fire}print(n);`
    );
    run(
      "TextTrackListEventMap." + type,
      tracks +
        `list.addEventListener('${type}',(e:TextTrackListEventMap['${type}'])=>print(e.type,e.target===list,${type === "change" ? "e.bubbles" : "e.track===track"}),{once:true});${fire}`
    );
  }
}
