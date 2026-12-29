import type { secureBrowser } from "./secure-browser.ts";

const start = `const devices=window.navigator.mediaDevices;`;
const listen = `let calls=0;const handler=(e:Event)=>{if(e.target===devices)calls++;};`;
const dispatch = `devices.dispatchEvent(new window.Event('devicechange'));print(calls);`;
// Reject empty constraints before any prompt or device capture.
const reject = `try{await request;}catch(e){print((e as Error).name);}`;

export function mediaDevices({ group, run }: ReturnType<typeof secureBrowser>) {
  run(
    "Navigator.mediaDevices",
    start +
      `print(devices===window.navigator.mediaDevices,devices instanceof window.EventTarget);`
  );
  group("MediaDevices", start, {
    "": `print(devices instanceof window.MediaDevices,typeof devices.getSupportedConstraints().width);`,
    prototype: `print(Object.getPrototypeOf(devices)===window.MediaDevices.prototype,devices.constructor===window.MediaDevices);`,
    getSupportedConstraints: `const a=devices.getSupportedConstraints();const b=devices.getSupportedConstraints();print(a!==b,Object.keys(a).sort().join(',')===Object.keys(b).sort().join(','));`,
    enumerateDevices: `const list=await devices.enumerateDevices();print(Array.isArray(list),list.every(d=>d instanceof window.MediaDeviceInfo),list.every(d=>['audioinput','videoinput','audiooutput'].includes(d.kind)));`,
    getUserMedia: `const request=devices.getUserMedia({});` + reject,
    getDisplayMedia: `const request=devices.getDisplayMedia({video:false});` + reject,
    addEventListener:
      listen +
      `devices.addEventListener('devicechange',handler,{once:true});` +
      dispatch +
      dispatch,
    removeEventListener:
      listen +
      `devices.addEventListener('devicechange',handler);devices.removeEventListener('devicechange',handler);` +
      dispatch,
    ondevicechange:
      listen +
      `devices.ondevicechange=handler;` +
      dispatch +
      `devices.ondevicechange=null;` +
      dispatch
  });
  run(
    "MediaDevicesEventMap.devicechange",
    start +
      `devices.addEventListener('devicechange',(e:MediaDevicesEventMap['devicechange'])=>print(e.type,e.target===devices,e.isTrusted),{once:true});devices.dispatchEvent(new window.Event('devicechange'));`
  );
  for (const key of [
    "aspectRatio",
    "autoGainControl",
    "backgroundBlur",
    "channelCount",
    "deviceId",
    "displaySurface",
    "echoCancellation",
    "facingMode",
    "frameRate",
    "groupId",
    "height",
    "noiseSuppression",
    "sampleRate",
    "sampleSize",
    "width"
  ]) {
    run(
      "MediaTrackSupportedConstraints." + key,
      start +
        `const supported=devices.getSupportedConstraints();print(Object.hasOwn(supported,'${key}'),supported.${key});`
    );
  }
  group(
    "MediaStreamConstraints",
    start + `const request=`,
    {
      audio: `devices.getUserMedia({audio:false});`,
      video: `devices.getUserMedia({video:false});`
    },
    reject
  );
  group(
    "DisplayMediaStreamOptions",
    start + `const request=`,
    {
      audio: `devices.getDisplayMedia({video:false,audio:true});`,
      video: `devices.getDisplayMedia({video:false,audio:false});`
    },
    reject
  );
}
