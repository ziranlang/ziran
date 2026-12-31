import type { secureBrowser } from "./secure-browser.ts";
// Inspect the browser's permission-limited descriptors without capturing media or logging identifiers.
const list = `const devices=await window.navigator.mediaDevices.enumerateDevices();const input=devices.find(d=>d.kind==='audioinput')!;`;
const video = `const video={contentType:'video/webm; codecs="vp8"',width:320,height:240,bitrate:100000,framerate:30};`;

export function mediaEnumeration({ run, group }: ReturnType<typeof secureBrowser>) {
  group("MediaDeviceInfo", list, {
    "": `print(input instanceof window.MediaDeviceInfo,input.kind);`,
    prototype: `print(window.MediaDeviceInfo.prototype.isPrototypeOf(input),Object.getPrototypeOf(window.InputDeviceInfo.prototype)===window.MediaDeviceInfo.prototype);`,
    deviceId: `print(typeof input.deviceId,input.deviceId===input.toJSON().deviceId,input.deviceId.length===0);`,
    groupId: `print(typeof input.groupId,input.groupId===input.toJSON().groupId,input.groupId.length===0);`,
    label: `print(typeof input.label,input.label===input.toJSON().label,input.label.length===0);`,
    kind: `print(input.kind,input.kind===input.toJSON().kind);`,
    toJSON: `const data=input.toJSON();print(Object.keys(data).sort().join(','),data.kind,data!==input.toJSON());`
  });
  group("InputDeviceInfo", list + `const device=input as InputDeviceInfo;`, {
    "": `print(device instanceof window.InputDeviceInfo,device.kind);`,
    prototype: `print(Object.getPrototypeOf(device)===window.InputDeviceInfo.prototype,device.constructor===window.InputDeviceInfo);`,
    getCapabilities: `const first=device.getCapabilities();const second=device.getCapabilities();print(first!==second,Object.keys(first).length,Object.keys(first).join(',')===Object.keys(second).join(','));`
  });
  run(
    "MediaTrackCapabilities.facingMode",
    `const canvas=window.document.createElement('canvas');const track=canvas.captureStream(24).getVideoTracks()[0];try{const modes=track.getCapabilities().facingMode!;print(Array.isArray(modes),modes.length);}finally{track.stop();}`
  );
  run(
    "KeySystemTrackConfiguration.robustness",
    video +
      `let reads=0;const result=await window.navigator.mediaCapabilities.decodingInfo({type:'media-source',video,keySystemConfiguration:{keySystem:'org.w3.clearkey',initDataType:'keyids',video:{get robustness(){reads++;return '';}}}});print(reads,result.supported,result.keySystemAccess?.keySystem);` +
      `const frame=window.document.createElement('iframe');frame.allow="encrypted-media 'none'";window.document.body.appendChild(frame);
try{const child=frame.contentWindow!;const m=child.navigator.mediaCapabilities;
const plain=await m.decodingInfo({type:'media-source',video});print(child.isSecureContext,plain.supported,plain.keySystemAccess===null);
try{const blocked=await m.decodingInfo({type:'media-source',video,keySystemConfiguration:{keySystem:'org.w3.clearkey'}});print(blocked.supported);}catch(e){print((e as Error).name);}
}finally{frame.remove();}
const query=(keySystem:string)=>window.navigator.mediaCapabilities.decodingInfo({type:'media-source',video,keySystemConfiguration:{keySystem}});
const unknown=await query('org.example.unsupported');print(unknown.supported,unknown.keySystemAccess===null);
try{await query('');}catch(e){print((e as Error).name);}
const hdr=await window.navigator.mediaCapabilities.decodingInfo({type:'media-source',video:{...video,hdrMetadataType:'smpteSt2086'},keySystemConfiguration:{keySystem:'org.w3.clearkey'}});print(hdr.supported,hdr.keySystemAccess===null);`
  );
  run(
    "Audio",
    `const a=new window.Audio();print(a instanceof window.HTMLAudioElement,a.localName,a.paused,a.ownerDocument===window.document);`
  );
}
