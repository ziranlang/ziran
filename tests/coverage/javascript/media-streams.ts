import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = ReturnType<typeof browserProbes>;
// A real canvas supplies the video track. No user devices or network are involved.
const canvas = `const canvas=document.createElement('canvas');canvas.width=64;canvas.height=32;`;
const capture =
  canvas +
  `const s=canvas.captureStream(12);const t=s.getVideoTracks()[0] as CanvasCaptureMediaStreamTrack;`;
const reject = (body: string) =>
  `try{${body};print('accepted');}catch(err){print((err as Error).name);}`;

export function mediaStreams(p: Probes) {
  const browser = browserProbes(p);
  streams(browser);
  tracks(browser);
  recording(browser);
}

function streams({ run, group }: Browser) {
  run(
    "HTMLCanvasElement.captureStream",
    capture +
      `print(s instanceof window.MediaStream,s.getVideoTracks().length,t.kind,t.readyState);` +
      reject("canvas.captureStream(-1)")
  );
  run(
    "MediaStream",
    capture +
      `const a=new window.MediaStream(s);const b=new window.MediaStream([t,t]);print(a!==s,a.getTracks()[0]===t,b.getTracks().length,new window.MediaStream().active);`
  );
  group("MediaStream", capture, {
    prototype: `print(Object.getPrototypeOf(s)===window.MediaStream.prototype,Object.getPrototypeOf(window.MediaStream.prototype)===window.EventTarget.prototype);`,
    active: `print(s.active);t.stop();print(s.active);`,
    id: `print(s.id.length>0,s.id!==s.clone().id,Reflect.set(s,'id','abc'));`,
    clone: `const copy=s.clone();const other=copy.getTracks()[0];print(copy!==s,other!==t,other.kind,other.id!==t.id);t.stop();print(copy.active,s.active);`,
    getAudioTracks: `print(s.getAudioTracks().length,s.getAudioTracks()!==s.getAudioTracks());`,
    getVideoTracks: `const list=s.getVideoTracks();list.pop();print(s.getVideoTracks().length,s.getVideoTracks()[0]===t);`,
    getTracks: `const tracks=s.getTracks();s.removeTrack(t);print(tracks.length,tracks[0]===t,s.getTracks().length);`,
    getTrackById: `print(s.getTrackById(t.id)===t,s.getTrackById('missing'));s.removeTrack(t);print(s.getTrackById(t.id));`,
    addTrack: `const a=new window.MediaStream();a.addTrack(t);a.addTrack(t);print(a.active,a.getTracks().length,a.getTracks()[0]===t);`,
    removeTrack: `s.removeTrack(t);s.removeTrack(t);print(s.active,s.getTracks().length,t.readyState);`
  });
  const event =
    capture + `const ev=new window.MediaStreamTrackEvent('addtrack',{track:t});`;
  run(
    "MediaStreamTrackEvent",
    event +
      `print(ev instanceof window.Event,ev.type,ev.bubbles);` +
      reject("Reflect.construct(window.MediaStreamTrackEvent,['addtrack',{}])")
  );
  group("MediaStreamTrackEvent", event, {
    prototype: `print(Object.getPrototypeOf(ev)===window.MediaStreamTrackEvent.prototype,Object.getPrototypeOf(window.MediaStreamTrackEvent.prototype)===window.Event.prototype);`,
    track: `print(ev.track===t,Reflect.set(ev,'track',t.clone()),ev.track===t);`
  });
  run(
    "MediaStreamTrackEventInit.track",
    capture +
      `const init:MediaStreamTrackEventInit={track:t};const ev=new window.MediaStreamTrackEvent('removetrack',init);init.track=t.clone();print(ev.track===t,ev.track===init.track);`
  );
  for (const type of ["addtrack", "removetrack"]) {
    const fire = `s.dispatchEvent(new window.MediaStreamTrackEvent('${type}',{track:t}));`;
    run(
      "MediaStream.on" + type,
      capture +
        `let count=0;s.on${type}=ev=>{if(ev.track===t)count++;};${fire}s.on${type}=null;${fire}print(count);`
    );
    run(
      "MediaStreamEventMap." + type,
      capture +
        `s.addEventListener('${type}',(ev:MediaStreamEventMap['${type}'])=>print(ev.type,ev.track===t,ev.target===s));` +
        fire
    );
  }
}

function tracks({ run, group }: Browser) {
  for (const owner of ["MediaStreamTrack", "CanvasCaptureMediaStreamTrack"]) {
    run(
      owner,
      capture +
        `print(t instanceof window.${owner},Object.prototype.toString.call(t));` +
        reject(`Reflect.construct(window.${owner},[])`)
    );
    run(
      owner + ".prototype",
      capture +
        `print(window.${owner}.prototype.isPrototypeOf(t),window.${owner}.prototype.constructor===window.${owner});`
    );
  }
  group("CanvasCaptureMediaStreamTrack", capture, {
    canvas: `print(t.canvas===canvas,t.canvas.width,t.canvas.height,Reflect.set(t,'canvas',null));`,
    requestFrame: `const track=canvas.captureStream(0).getVideoTracks()[0] as CanvasCaptureMediaStreamTrack;canvas.getContext('2d')!.fillRect(0,0,4,4);print(track.requestFrame(),track.readyState);${reject("track.requestFrame.call({})")}`
  });
  group("MediaStreamTrack", capture, {
    kind: `print(t.kind,t.clone().kind,Reflect.set(t,'kind','audio'));`,
    label: `print(typeof t.label,t.label===t.clone().label,Reflect.set(t,'label','changed'));`,
    enabled: `print(t.enabled);t.enabled=false;const other=t.clone();t.enabled=true;print(other.enabled,t.enabled);`,
    muted: `print(t.muted,Reflect.set(t,'muted',true));t.enabled=false;print(t.muted);`,
    readyState: `print(t.readyState);t.stop();print(t.readyState);`,
    stop: `let ended=0;t.onended=()=>ended++;t.stop();t.stop();print(t.readyState,s.active,ended);`,
    clone: `const other=t.clone();other.stop();print(t!==other,other.readyState,t.readyState,other.id!==t.id);`,
    id: `print(t.id.length>0,t.id===s.getTracks()[0].id,t.id!==t.clone().id);`,
    contentHint: `print(t.contentHint.length);t.contentHint='detail';print(t.contentHint);t.contentHint='speech';print(t.contentHint);`,
    getCapabilities: `const caps=t.getCapabilities();print(caps.width!.max,caps.height!.max,caps.frameRate!.max,t.getCapabilities()!==caps);`,
    getSettings: `const opts=t.getSettings();print(opts.width,opts.height,opts.frameRate);opts.width=1;print(t.getSettings().width);`,
    getConstraints: `const a=t.getConstraints();a.width=1;print(t.getConstraints()!==a,t.getConstraints().width);`
  });
  run(
    "MediaStreamTrack.applyConstraints",
    capture +
      `await t.applyConstraints({width:{ideal:32}});print(t.getSettings().width);try{await t.applyConstraints({width:{exact:4096}});}catch(err){print((err as OverconstrainedError).name,(err as OverconstrainedError).constraint);}print(t.getSettings().width);`,
    true
  );
  for (const [key, value] of Object.entries({
    width: 32,
    height: 16,
    frameRate: 6,
    aspectRatio: 2
  })) {
    run(
      "MediaTrackSettings." + key,
      capture +
        `const a=t.getSettings();print(a.${key});a.${key}=0;print(t.getSettings().${key});`
    );
    run(
      "MediaTrackCapabilities." + key,
      capture +
        `const a=t.getCapabilities();const r=a.${key}!;print(r.min,r.max,r.max!>=t.getSettings().${key}!);`
    );
    run(
      "MediaTrackConstraintSet." + key,
      capture +
        `const opts:MediaTrackConstraintSet={${key}:{ideal:${value}}};await t.applyConstraints(opts);print(JSON.stringify(t.getConstraints().${key}),t.getSettings().${key});`,
      true
    );
  }
  run(
    "MediaTrackConstraints.advanced",
    capture +
      `await t.applyConstraints({advanced:[{width:4096},{width:32}]});print(t.getSettings().width,t.getConstraints().advanced!.length);`,
    true
  );
  for (const type of ["mute", "unmute", "ended"]) {
    const fire = `t.dispatchEvent(new window.Event('${type}'));`;
    run(
      "MediaStreamTrack.on" + type,
      capture +
        `let count=0;t.on${type}=ev=>{if(ev.target===t)count++;};${fire}t.on${type}=null;${fire}print(count);`
    );
    run(
      "MediaStreamTrackEventMap." + type,
      capture +
        `t.addEventListener('${type}',(ev:MediaStreamTrackEventMap['${type}'])=>print(ev.type,ev.target===t,ev.bubbles));` +
        fire
    );
  }
}

function recording({ run, group }: Browser) {
  const recorder =
    capture + `const r=new window.MediaRecorder(s,{mimeType:'video/webm;codecs=vp8'});`;
  run(
    "MediaRecorder",
    recorder +
      `print(r instanceof window.EventTarget,r.stream===s,r.state);` +
      reject("new window.MediaRecorder(s,{mimeType:'video/unsupported'})")
  );
  group("MediaRecorder", recorder, {
    prototype: `print(Object.getPrototypeOf(r)===window.MediaRecorder.prototype,Object.getPrototypeOf(window.MediaRecorder.prototype)===window.EventTarget.prototype);`,
    stream: `print(r.stream===s,Reflect.set(r,'stream',null),r.stream.getTracks()[0]===t);`,
    mimeType: `print(r.mimeType,Reflect.set(r,'mimeType','video/other'));`,
    state: `print(r.state);r.start();print(r.state);r.pause();print(r.state);r.resume();print(r.state);r.stop();print(r.state);`,
    start: `r.start();print(r.state);${reject("r.start()")}r.stop();`,
    stop: `r.start();r.stop();r.stop();print(r.state,t.readyState);`,
    pause: `${reject("r.pause()")}r.start();r.pause();r.pause();print(r.state);r.stop();`,
    resume: `${reject("r.resume()")}r.start();r.pause();r.resume();print(r.state);r.stop();`,
    requestData: `${reject("r.requestData()")}r.start();r.requestData();print(r.state);r.stop();`
  });
  run(
    "MediaRecorder.isTypeSupported",
    `const C=window.MediaRecorder;print(C.isTypeSupported(''),C.isTypeSupported('video/webm;codecs=vp8'),C.isTypeSupported('video/unsupported'));`
  );
  for (const key of ["audioBitsPerSecond", "videoBitsPerSecond"]) {
    run(
      "MediaRecorder." + key,
      recorder + `print(r.${key},Reflect.set(r,'${key}',1),r.${key});`
    );
  }
  for (const [key, value] of Object.entries({
    audioBitsPerSecond: 96000,
    videoBitsPerSecond: 400000,
    bitsPerSecond: 700000,
    mimeType: "'video/webm'"
  })) {
    run(
      "MediaRecorderOptions." + key,
      capture +
        `const opts:MediaRecorderOptions={${key}:${value}};const r=new window.MediaRecorder(s,opts);print(r.audioBitsPerSecond,r.videoBitsPerSecond,r.mimeType);`
    );
  }
  for (const type of ["dataavailable", "error", "pause", "resume", "start", "stop"]) {
    const event =
      type === "dataavailable"
        ? `new window.BlobEvent('dataavailable',{data:new Blob(['abc'])})`
        : `new window.Event('${type}')`;
    const fire = `r.dispatchEvent(${event});`;
    run(
      "MediaRecorder.on" + type,
      recorder +
        `let count=0;r.on${type}=ev=>{if(ev.target===r)count++;};${fire}r.on${type}=null;${fire}print(count);`
    );
    run(
      "MediaRecorderEventMap." + type,
      recorder +
        `r.addEventListener('${type}',(ev:MediaRecorderEventMap['${type}'])=>print(ev.type,ev.target===r,${type === "dataavailable" ? "ev.data.size" : "ev.bubbles"}));` +
        fire
    );
  }
  for (const [owner, target, type] of [
    ["MediaStream", "s", "addtrack"],
    ["MediaStreamTrack", "t", "mute"],
    ["CanvasCaptureMediaStreamTrack", "t", "ended"],
    ["MediaRecorder", "r", "start"]
  ]) {
    const base =
      (target === "r" ? recorder : capture) +
      `const obj:${owner}=${target};let n=0;const listener=()=>{n++;};obj.addEventListener('${type}',listener);`;
    const fire = `obj.dispatchEvent(new window.Event('${type}'));print(n);`;
    run(
      owner + ".addEventListener",
      base + `obj.addEventListener('${type}',listener);` + fire
    );
    run(
      owner + ".removeEventListener",
      base + fire + `obj.removeEventListener('${type}',listener);` + fire
    );
  }
}
