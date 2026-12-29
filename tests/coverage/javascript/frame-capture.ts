import type { secureBrowser } from "./secure-browser.ts";

const start = `const canvas=window.document.createElement('canvas');canvas.width=32;canvas.height=24;const ctx=canvas.getContext('2d')!;ctx.fillStyle='red';ctx.fillRect(0,0,32,24);const track=canvas.captureStream(30).getVideoTracks()[0];try{const capture=new window.ImageCapture(track);`;
const end = `}finally{track.stop();}`;
const draw = `const timer=window.setInterval(()=>{ctx.fillStyle='red';ctx.fillRect(0,0,32,24);},20);try{`;

export function frameCapture({ group }: ReturnType<typeof secureBrowser>) {
  group(
    "ImageCapture",
    start,
    {
      "": `print(capture instanceof window.ImageCapture,capture.track.kind);`,
      prototype: `print(Object.getPrototypeOf(capture)===window.ImageCapture.prototype,capture.constructor===window.ImageCapture);`,
      track: `print(capture.track===track,capture.track.readyState);track.stop();print(capture.track.readyState);`,
      grabFrame:
        draw +
        `const frame=await capture.grabFrame();try{ctx.drawImage(frame,0,0);print(frame.width,frame.height,ctx.getImageData(10,10,1,1).data[0]>200);}finally{frame.close();}}finally{window.clearInterval(timer);}`,
      getPhotoCapabilities: `const caps=await capture.getPhotoCapabilities();print(caps.redEyeReduction,typeof caps.imageWidth,typeof caps.imageHeight);`,
      getPhotoSettings: `const settings=await capture.getPhotoSettings();print(settings.imageWidth,settings.imageHeight);`,
      takePhoto: `track.stop();const request=capture.takePhoto();try{await request;}catch(e){print((e as Error).name,track.readyState);}`
    },
    end
  );
  group(
    "PhotoCapabilities",
    start + `const caps=await capture.getPhotoCapabilities();`,
    { redEyeReduction: `print(caps.redEyeReduction);` },
    end
  );
  for (const name of [
    "imageWidth",
    "imageHeight",
    "redEyeReduction",
    "fillLightMode"
  ]) {
    group(
      "PhotoSettings",
      start +
        `let reads=0;const settings={get ${name}(){reads++;return ${name === "fillLightMode" ? "'off' as const" : name === "redEyeReduction" ? "false" : "12"};}};track.stop();const request=capture.takePhoto(settings);`,
      { [name]: `try{await request;}catch(e){print(reads,(e as Error).name);}` },
      end
    );
  }
}
