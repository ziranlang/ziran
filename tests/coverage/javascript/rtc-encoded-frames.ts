import type { browserProbes } from "./browser.ts";
import { negotiate, withPeers } from "./rtc-negotiation.ts";
// Retain the first encoded frame until the document has inspected it. Writing it back
// to the transform stream would detach the frame data before the comparison.
export function rtcEncodedFrames({ run }: ReturnType<typeof browserProbes>) {
  function inspect(
    name: string,
    kind: "audio" | "video",
    check: string,
    receive = false
  ) {
    run(
      name,
      withPeers(`const a=new window.RTCPeerConnection({iceServers:[]}),b=new window.RTCPeerConnection({iceServers:[]});
const url=URL.createObjectURL(new Blob(["self.onrtctransform=async e=>{const t=e.transformer;const reader=t.readable.getReader();const {value}=await reader.read();self.postMessage(value);};"],{type:'text/javascript'}));const worker=new window.Worker(url);
${kind === "audio" ? `const ac=new window.AudioContext();const osc=ac.createOscillator();const dest=ac.createMediaStreamDestination();osc.connect(dest);osc.start();const stream=dest.stream;` : `const c=document.createElement('canvas');c.width=64;c.height=48;const ctx=c.getContext('2d')!;const stream=c.captureStream(20);let step=0;const timer=window.setInterval(()=>{ctx.fillStyle=step++%2?'red':'blue';ctx.fillRect(0,0,64,48);},40);`}
const track=stream.getTracks()[0];try{const sender=a.addTrack(track,stream);const transform=new window.RTCRtpScriptTransform(worker);${receive ? `let receiver!:RTCRtpReceiver;b.ontrack=e=>{receiver=e.receiver;receiver.transform=transform;};` : `sender.transform=transform;`}const next=new Promise<RTCEncoded${kind === "video" ? "Video" : "Audio"}Frame>((resolve,reject)=>{worker.onmessage=e=>resolve(e.data);worker.onerror=()=>reject(Error('worker failed'));});${negotiate}const f=await Promise.race([next,new Promise<never>((_,reject)=>window.setTimeout(()=>reject(Error('no frame')),5000))]);const m=f.getMetadata();${check}}finally{worker.terminate();URL.revokeObjectURL(url);a.close();b.close();track.stop();${kind === "audio" ? "osc.stop();await ac.close();" : "window.clearInterval(timer);"}}`),
      true
    );
  }
  for (const kind of ["audio", "video"] as const) {
    const owner = kind === "audio" ? "RTCEncodedAudioFrame" : "RTCEncodedVideoFrame";
    inspect(
      owner,
      kind,
      `print(f instanceof window.${owner},Object.prototype.toString.call(f));`
    );
    inspect(
      owner + ".prototype",
      kind,
      `print(Object.getPrototypeOf(f)===window.${owner}.prototype,f.constructor===window.${owner});`
    );
    inspect(
      owner + ".data",
      kind,
      `const bytes=f.data;print(bytes instanceof ArrayBuffer,bytes.byteLength>0);f.data=bytes.slice(0,1);print(f.data.byteLength);`
    );
    inspect(
      owner + ".timestamp",
      kind,
      `print(Number.isInteger(f.timestamp),f.timestamp===m.rtpTimestamp);`
    );
    inspect(
      owner + ".getMetadata",
      kind,
      `print(m!==f.getMetadata(),m.synchronizationSource===f.getMetadata().synchronizationSource,m.mimeType!.startsWith('${kind}/'));`
    );
  }
  inspect("RTCEncodedVideoFrame.type", "video", `print(f.type,f.data.byteLength>0);`);
  for (const [key, check] of Object.entries({
    contributingSources: `Array.isArray(v)`,
    mimeType: `v.startsWith('video/')`,
    payloadType: `sender.getParameters().codecs.some(c=>c.payloadType===v)`,
    rtpTimestamp: `v===f.timestamp`,
    synchronizationSource: `Number.isInteger(v)&&v>0`,
    dependencies: `Array.isArray(v)&&v.length===0`,
    frameId: `Number.isInteger(v)`,
    height: `v===48`,
    width: `v===64`,
    spatialIndex: `Number.isInteger(v)`,
    temporalIndex: `Number.isInteger(v)`
  })) {
    const common = [
      "contributingSources",
      "mimeType",
      "payloadType",
      "rtpTimestamp",
      "synchronizationSource"
    ].includes(key);
    inspect(
      (common ? "RTCEncodedFrameMetadata." : "RTCEncodedVideoFrameMetadata.") + key,
      "video",
      `const v=m.${key}!;print(typeof v,${check});`
    );
  }
  inspect(
    "RTCEncodedAudioFrameMetadata.sequenceNumber",
    "audio",
    `print(typeof m.sequenceNumber,Number.isInteger(m.sequenceNumber));`,
    true
  );
  inspect(
    "RTCRtpSender.transform",
    "video",
    `print(sender.transform===transform,f.data.byteLength>0);sender.transform=null;print(sender.transform===null);`
  );
  inspect(
    "RTCRtpReceiver.transform",
    "audio",
    `print(receiver.transform===transform,f.data.byteLength>0);receiver.transform=null;print(receiver.transform===null);`,
    true
  );
  inspect(
    "RTCRtpScriptTransform",
    "audio",
    `print(transform instanceof window.RTCRtpScriptTransform,Object.prototype.toString.call(transform));`
  );
  inspect(
    "RTCRtpScriptTransform.prototype",
    "video",
    `print(Object.getPrototypeOf(transform)===window.RTCRtpScriptTransform.prototype);`
  );
}
