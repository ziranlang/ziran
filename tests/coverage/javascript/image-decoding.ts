import type { secureBrowser } from "./secure-browser.ts";
// Produce the encoded bytes with the browser's PNG encoder in each fresh realm.
const png = `const canvas=new window.OffscreenCanvas(4,2);const ctx=canvas.getContext('2d')!;ctx.fillStyle='#ff0000';ctx.fillRect(0,0,4,2);const blob=await canvas.convertToBlob({type:'image/png'});const data=await blob.arrayBuffer();const type=blob.type;`;
const start =
  png +
  `const decoder=new window.ImageDecoder({type,data});try{await decoder.tracks.ready;const tracks=decoder.tracks;const track=tracks.selectedTrack!;`;
const end = `}finally{decoder.close();}`;
const decode = `const result=await decoder.decode();const frame=result.image;try{`;
const close = `}finally{frame.close();}`;

export function imageDecoding({ run, group }: ReturnType<typeof secureBrowser>) {
  group(
    "ImageDecoder",
    start,
    {
      "": `print(decoder instanceof window.ImageDecoder,decoder.type);`,
      prototype: `print(Object.getPrototypeOf(decoder)===window.ImageDecoder.prototype,decoder.constructor===window.ImageDecoder);`,
      type: `print(decoder.type,decoder.type===blob.type);`,
      complete: `await decoder.completed;print(decoder.complete);`,
      completed: `const done=decoder.completed;await done;print(done===decoder.completed,decoder.complete);`,
      tracks: `print(decoder.tracks===tracks,tracks.length,tracks.selectedIndex);`,
      decode:
        decode +
        `const pixels=new Uint8Array(frame.allocationSize({format:'RGBA'}));await frame.copyTo(pixels,{format:'RGBA'});print(frame.displayWidth,frame.displayHeight,pixels.slice(0,4).join(','));` +
        close,
      reset:
        `decoder.reset();` +
        decode +
        `print(result.complete,frame.codedWidth);` +
        close,
      close: `decoder.close();print(tracks.length);try{await decoder.decode();}catch(e){print((e as Error).name);}`
    },
    end
  );
  run(
    "ImageDecoder.isTypeSupported",
    `print(await window.ImageDecoder.isTypeSupported('image/png'),await window.ImageDecoder.isTypeSupported('text/plain'));`
  );
  group(
    "ImageTrackList",
    start,
    {
      "": `print(tracks instanceof window.ImageTrackList,tracks[0]===track);`,
      prototype: `print(Object.getPrototypeOf(tracks)===window.ImageTrackList.prototype,tracks.constructor===window.ImageTrackList);`,
      length: `print(tracks.length,tracks[tracks.length]===undefined);`,
      ready: `const ready=tracks.ready;await ready;print(ready===tracks.ready,tracks.length);`,
      selectedIndex: `print(tracks.selectedIndex);track.selected=false;print(tracks.selectedIndex);`,
      selectedTrack: `print(tracks.selectedTrack===tracks[0]);track.selected=false;print(tracks.selectedTrack===null);`,
      "[Symbol.iterator]": `const it=tracks[Symbol.iterator]();print(it.next().value===track,it.next().done);`
    },
    end
  );
  group(
    "ImageTrack",
    start,
    {
      "": `print(track instanceof window.ImageTrack,track.selected);`,
      prototype: `print(Object.getPrototypeOf(track)===window.ImageTrack.prototype,track.constructor===window.ImageTrack);`,
      animated: `print(track.animated,track.frameCount);`,
      frameCount: `await decoder.completed;print(track.frameCount,track.selected);`,
      repetitionCount: `print(track.repetitionCount,track.animated);`,
      selected: `print(track.selected);track.selected=false;print(track.selected);track.selected=true;print(track.selected,tracks.selectedIndex);`
    },
    end
  );
  group(
    "ImageDecodeResult",
    start + decode,
    {
      complete: `print(result.complete,decoder.complete);`,
      image: `print(frame instanceof window.VideoFrame,frame.codedWidth,frame.codedHeight);`
    },
    close + end
  );
  group(
    "ImageDecodeOptions",
    start,
    {
      completeFramesOnly: `const r=await decoder.decode({completeFramesOnly:true});print(r.complete,r.image.displayHeight);r.image.close();`,
      frameIndex: `try{await decoder.decode({frameIndex:1});}catch(e){print((e as Error).name,track.frameCount);}`
    },
    end
  );
  for (const [key, option] of Object.entries({
    type: `type:'IMAGE/PNG'`,
    data: `data:new Uint8Array(data)`,
    colorSpaceConversion: `colorSpaceConversion:'none'`,
    desiredWidth: `desiredWidth:2,desiredHeight:1`,
    desiredHeight: `desiredHeight:4,desiredWidth:8`,
    preferAnimation: `preferAnimation:true`,
    transfer: `transfer:[data]`
  })) {
    run(
      "ImageDecoderInit." + key,
      png +
        `const input={type,data};const decoder=new window.ImageDecoder({...input,${option}});try{` +
        decode +
        `print(decoder.type,frame.displayWidth,frame.displayHeight,decoder.tracks.selectedTrack!.animated,data.byteLength===0);` +
        close +
        end
    );
  }
}
