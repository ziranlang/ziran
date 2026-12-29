import type { browserProbes } from "./browser.ts";
import { negotiate, withPeers } from "./rtc-negotiation.ts";

const video = `const v=document.createElement('video');v.muted=true;v.playsInline=true;`;
const setup =
  video +
  `const c=document.createElement('canvas');c.width=80;c.height=48;const ctx=c.getContext('2d')!;const stream=c.captureStream(20);v.srcObject=stream;let step=0;const timer=window.setInterval(()=>{ctx.fillStyle=step++%2?'red':'blue';ctx.fillRect(0,0,80,48);},40);`;
const frame = (ready = "true") =>
  `let cancelled=false;const first=v.requestVideoFrameCallback(()=>{cancelled=true;});v.cancelVideoFrameCallback(first);let handle=0;const data=await new Promise<VideoFrameCallbackMetadata>((resolve,reject)=>{const timeout=window.setTimeout(()=>reject(Error('no video frame')),5000);const observe:VideoFrameRequestCallback=(now,m)=>{if(${ready}){window.clearTimeout(timeout);resolve(m);}else{v.requestVideoFrameCallback(observe);}};handle=v.requestVideoFrameCallback(observe);v.play().catch(reject);});`;
const finish = `}finally{window.clearInterval(timer);v.pause();v.srcObject=null;stream.getTracks()[0].stop();}`;

export function videoPresentation({ run }: ReturnType<typeof browserProbes>) {
  function play(name: string, body: string) {
    run(name, setup + `try{` + frame() + body + finish, true);
  }
  // Read back two different frames. Metadata alone cannot distinguish a live
  // stream from a repeated snapshot or a video that never receives pixels.
  run(
    "HTMLVideoElement.requestVideoFrameCallback",
    video +
      `const c=document.createElement('canvas');c.width=80;c.height=48;
       const ctx=c.getContext('2d')!,out=document.createElement('canvas').getContext('2d')!;
       const stream=c.captureStream(20);v.srcObject=stream;
       let color='red';const draw=()=>{ctx.fillStyle=color;ctx.fillRect(0,0,80,48);};
       const timer=window.setInterval(draw,40);draw();try{
       let previous=0;
       for(const channel of [0,2]){
         const data=await new Promise<VideoFrameCallbackMetadata>((resolve,reject)=>{
           const timeout=window.setTimeout(()=>reject(Error('missing frame color')),5000);
           const observe:VideoFrameRequestCallback=(now,m)=>{
             out.drawImage(v,0,0);const pixel=out.getImageData(3,3,1,1).data;
             if(pixel[channel]>230&&pixel[2-channel]<25&&pixel[3]===255){window.clearTimeout(timeout);resolve(m);}
             else v.requestVideoFrameCallback(observe);
           };
           const handle=v.requestVideoFrameCallback(observe);print(handle>0);
           if(v.paused)v.play().catch(reject);
         });
         print(data.width===v.videoWidth,data.height===v.videoHeight,data.presentedFrames>previous);
         previous=data.presentedFrames;color='blue';draw();
       }` +
      finish,
    true
  );
  play(
    "HTMLVideoElement.cancelVideoFrameCallback",
    `print(first>0,handle!==first,cancelled);`
  );
  for (const [key, check] of Object.entries({
    expectedDisplayTime: `v>=data.presentationTime`,
    height: `v===48`,
    width: `v===80`,
    mediaTime: `v>=0`,
    presentationTime: `v>0`,
    presentedFrames: `v>=1`
  })) {
    play(
      "VideoFrameCallbackMetadata." + key,
      `{const v=data.${key};print(typeof v,${check});}`
    );
  }
  // These timestamps and decode durations are specific to a received track.
  const remote = `const a=new window.RTCPeerConnection({iceServers:[]}),b=new window.RTCPeerConnection({iceServers:[]});try{a.addTrack(stream.getVideoTracks()[0],stream);${negotiate}v.srcObject=new window.MediaStream([b.getReceivers()[0].track]);`;
  for (const key of [
    "captureTime",
    "processingDuration",
    "receiveTime",
    "rtpTimestamp"
  ]) {
    run(
      "VideoFrameCallbackMetadata." + key,
      withPeers(
        setup +
          `try{` +
          remote +
          frame(`m.${key}!==undefined`) +
          `const value=data.${key};print(typeof value,Number.isFinite(value),value!>=0);}finally{a.close();b.close();}` +
          finish
      ),
      true
    );
  }
  const quality = `const q=v.getVideoPlaybackQuality();`;
  for (const [key, check] of Object.entries({
    VideoPlaybackQuality: `q instanceof window.VideoPlaybackQuality`,
    "VideoPlaybackQuality.prototype": `Object.getPrototypeOf(q)===window.VideoPlaybackQuality.prototype`,
    "HTMLVideoElement.getVideoPlaybackQuality": `q!==v.getVideoPlaybackQuality()&&q.totalVideoFrames>=1`,
    "VideoPlaybackQuality.creationTime": `Number.isFinite(q.creationTime)&&q.creationTime<=performance.now()`,
    "VideoPlaybackQuality.totalVideoFrames": `q.totalVideoFrames>=1`,
    "VideoPlaybackQuality.droppedVideoFrames": `q.droppedVideoFrames>=0&&q.droppedVideoFrames<=q.totalVideoFrames`,
    "VideoPlaybackQuality.corruptedVideoFrames": `q.corruptedVideoFrames>=0&&q.corruptedVideoFrames<=q.totalVideoFrames`
  })) {
    play(key, quality + `print(${check});`);
  }
  run(
    "HTMLVideoElement.requestPictureInPicture",
    video +
      `try{const request=v.requestPictureInPicture();print(request instanceof Promise);await request;}catch(e){print(v.readyState,(e as Error).name);}`,
    true
  );
  run(
    "Document.exitPictureInPicture",
    `try{const exit=document.exitPictureInPicture();print(exit instanceof Promise);await exit;}catch(e){print(document.pictureInPictureElement===null,(e as Error).name);}`,
    true
  );
}
