import type { browserProbes } from "./browser.ts";

const metadata = `const data=new window.MediaMetadata({title:'Track',album:'Set',artist:'Artist'});`;
const session = `const s=window.navigator.mediaSession;`;
const reject = (expr: string) =>
  `try{${expr};print('accepted');}catch(e){print((e as Error).name);}`;
const art = `const image:MediaImage={src:'https://example.org/art.png',sizes:'64x64',type:'image/png'};`;

export function mediaSession({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "MediaMetadata",
    metadata +
      `print(data instanceof window.MediaMetadata,Object.prototype.toString.call(data),data.title,data.album,data.artist);`
  );
  group("MediaMetadata", metadata, {
    prototype: `print(Object.getPrototypeOf(data)===window.MediaMetadata.prototype,window.MediaMetadata.prototype.constructor===window.MediaMetadata);`,
    artwork:
      art +
      `print(data.artwork.length);data.artwork=[image];print(data.artwork.length,Object.isFrozen(data.artwork),data.artwork[0]===image);` +
      reject(`data.artwork=[{src:'http://['}]`) +
      `print(data.artwork[0].src);`
  });
  for (const key of ["title", "artist", "album"]) {
    run(
      "MediaMetadata." + key,
      metadata +
        `print(data.${key});data.${key}='Second';print(data.${key},new window.MediaMetadata().${key}==='');`
    );
    run(
      "MediaMetadataInit." + key,
      `const init:MediaMetadataInit={${key}:'First'};const data=new window.MediaMetadata(init);init.${key}='Second';print(data.${key},new window.MediaMetadata(init).${key});`
    );
  }
  run(
    "MediaMetadataInit.artwork",
    art +
      `const init:MediaMetadataInit={artwork:[image]};const data=new window.MediaMetadata(init);init.artwork=[];print(data.artwork[0].src,new window.MediaMetadata(init).artwork.length);`
  );
  for (const [key, other] of [
    ["src", "https://example.org/second.png"],
    ["type", "image/jpeg"],
    ["sizes", "128x128"]
  ]) {
    run(
      "MediaImage." + key,
      art +
        `const data=new window.MediaMetadata({artwork:[image]});image.${key}='${other}';print(data.artwork[0].${key},new window.MediaMetadata({artwork:[image]}).artwork[0].${key});`
    );
  }
  run(
    "Navigator.mediaSession",
    session +
      `print(s===window.navigator.mediaSession,s instanceof window.MediaSession,Reflect.set(window.navigator,'mediaSession',null));`
  );
  run(
    "MediaSession",
    session +
      `print(Object.prototype.toString.call(s));` +
      reject("Reflect.construct(window.MediaSession,[])")
  );
  group("MediaSession", session, {
    prototype: `print(Object.getPrototypeOf(s)===window.MediaSession.prototype,window.MediaSession.prototype.constructor===window.MediaSession);`,
    metadata:
      metadata +
      `s.metadata=data;print(s.metadata===data);data.title='Changed';print(s.metadata.title);s.metadata=null;print(s.metadata===null);`,
    playbackState: `print(s.playbackState);s.playbackState='playing';print(s.playbackState);s.playbackState='paused';print(s.playbackState);s.playbackState='none';print(s.playbackState);`,
    setActionHandler:
      `print(s.setActionHandler('play',()=>{}));print(s.setActionHandler('play',null));` +
      reject(`Reflect.apply(s.setActionHandler,s,['unknown',null])`),
    setPositionState:
      `print(s.setPositionState({duration:10,position:3,playbackRate:1.5}));print(s.setPositionState());` +
      reject(`s.setPositionState({position:1})`),
    setCameraActive:
      `print(s.setCameraActive(false));` +
      reject("Reflect.apply(s.setCameraActive,s,[])"),
    setMicrophoneActive:
      `print(s.setMicrophoneActive(false));` +
      reject("Reflect.apply(s.setMicrophoneActive,s,[])")
  });
  for (const [key, value] of [
    ["duration", -1],
    ["position", 11],
    ["playbackRate", 0]
  ]) {
    run(
      "MediaPositionState." + key,
      session +
        `const state:MediaPositionState={duration:10,position:2,playbackRate:1};print(s.setPositionState(state));state.${key}=${value};` +
        reject("s.setPositionState(state)") +
        `s.setPositionState();`
    );
  }
}
