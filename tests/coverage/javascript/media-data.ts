import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

type Browser = ReturnType<typeof browserProbes>;
const reject = (body: string) =>
  `try{${body};print('accepted');}catch(err){print((err as Error).name);}`;

export function mediaData(p: Probes) {
  const browser = browserProbes(p);
  audio(browser);
  chunks(browser);
  frames(browser);
  colors(browser);
}

function audio({ run, group }: Browser) {
  // Planar samples distinguish channel selection from interleaved frame offsets.
  const init = `const bytes=new Uint8Array([1,2,3,4,10,20,30,40]);const init:AudioDataInit={format:'u8-planar',sampleRate:8000,numberOfFrames:4,numberOfChannels:2,timestamp:-42,data:bytes};`;
  const audio = init + `const a=new window.AudioData(init);`;
  run(
    "AudioData",
    audio +
      `print(a instanceof window.AudioData,Object.prototype.toString.call(a));` +
      reject("new window.AudioData({...init,data:new Uint8Array(7)})") +
      "a.close();"
  );
  group("AudioData", audio, {
    prototype: `print(Object.getPrototypeOf(a)===window.AudioData.prototype,window.AudioData.prototype.constructor===window.AudioData);a.close();`,
    allocationSize: `print(a.allocationSize({planeIndex:0}),a.allocationSize({format:'f32',planeIndex:0}),a.allocationSize({frameOffset:1,planeIndex:1}));${reject("a.allocationSize({planeIndex:2})")}a.close();`,
    clone: `const b=a.clone();a.close();const out=new Uint8Array(4);b.copyTo(out,{planeIndex:1});print(b!==a,out.join(),b.numberOfFrames);b.close();`,
    close: `a.close();a.close();print(a.format,a.numberOfFrames,a.numberOfChannels,a.timestamp);${reject("a.clone()")}`,
    copyTo: `bytes.fill(0);const out=new Uint8Array(6);a.copyTo(out.subarray(1),{planeIndex:1});print(out.join());${reject("a.copyTo(new Uint8Array(2),{planeIndex:0})")}a.close();`
  });
  for (const key of [
    "format",
    "duration",
    "sampleRate",
    "numberOfChannels",
    "numberOfFrames",
    "timestamp"
  ]) {
    run(
      "AudioData." + key,
      audio + `print(a.${key},Reflect.set(a,'${key}',0));a.close();print(a.${key});`
    );
  }
  for (const [key, value] of Object.entries({
    format: "'u8'",
    sampleRate: 16000,
    numberOfChannels: 1,
    numberOfFrames: 2,
    timestamp: 123456,
    data: "new Uint8Array([9,8,7,6,5,4,3,2])",
    transfer: "[bytes.buffer]"
  })) {
    run(
      "AudioDataInit." + key,
      init +
        `init.${key}=${value};const a=new window.AudioData(init);const out=new Uint8Array(8);a.copyTo(out,{planeIndex:0});print(a.format,a.numberOfChannels,a.numberOfFrames,a.sampleRate,a.duration,a.timestamp,bytes.byteLength,out.join());a.close();`
    );
  }
  for (const [key, value] of Object.entries({
    format: "'u8'",
    frameCount: 2,
    frameOffset: 1,
    planeIndex: 1
  })) {
    run(
      "AudioDataCopyToOptions." + key,
      audio +
        `const opts:AudioDataCopyToOptions={planeIndex:0};opts.${key}=${value};const out=new Uint8Array(a.allocationSize(opts));a.copyTo(out,opts);print(out.length,out.join());a.close();`
    );
  }
}

function chunks({ run, group }: Browser) {
  for (const owner of ["EncodedAudioChunk", "EncodedVideoChunk"]) {
    const init = `const bytes=new Uint8Array([9,4,5,6,8]);const opts:${owner}Init={type:'key',timestamp:-7,duration:55,data:bytes.subarray(1,4)};`;
    const base = init + `const a=new window.${owner}(opts);`;
    run(
      owner,
      base +
        `print(a instanceof window.${owner},Object.prototype.toString.call(a));` +
        reject(`Reflect.construct(window.${owner},[{...opts,type:'bad'}])`)
    );
    group(owner, base, {
      prototype: `print(Object.getPrototypeOf(a)===window.${owner}.prototype,window.${owner}.prototype.constructor===window.${owner});`,
      copyTo: `bytes.fill(0);const out=new Uint8Array(5);a.copyTo(out.subarray(1));print(out.join());${reject("a.copyTo(new Uint8Array(2))")}`
    });
    for (const key of ["byteLength", "timestamp", "duration", "type"]) {
      run(
        owner + "." + key,
        base +
          `const b=new window.${owner}({type:'delta',timestamp:8,data:new Uint8Array(0)});print(a.${key},b.${key},Reflect.set(a,'${key}',0));`
      );
    }
    for (const [key, value] of Object.entries({
      data: "bytes.subarray(2)",
      duration: 78,
      timestamp: 999,
      type: "'delta'"
    })) {
      run(
        owner + "Init." + key,
        init +
          `opts.${key}=${value};const a=new window.${owner}(opts);const out=new Uint8Array(a.byteLength);a.copyTo(out);print(a.type,a.duration,a.timestamp,out.join());`
      );
    }
    if (owner === "EncodedAudioChunk") {
      run(
        "EncodedAudioChunkInit.transfer",
        init +
          `opts.transfer=[bytes.buffer];const a=new window.EncodedAudioChunk(opts);const out=new Uint8Array(a.byteLength);a.copyTo(out);print(bytes.byteLength,out.join());`
      );
    }
  }
}

function frames({ run, group }: Browser) {
  const pixels = `const bytes=new Uint8Array([255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255]);`;
  const init =
    pixels +
    `const opts:VideoFrameBufferInit={format:'RGBA',codedWidth:2,codedHeight:2,timestamp:17,duration:250};`;
  const frame = init + `const f=new window.VideoFrame(bytes,opts);`;
  run(
    "VideoFrame",
    frame +
      `print(f instanceof window.VideoFrame,Object.prototype.toString.call(f));` +
      reject("new window.VideoFrame(bytes.subarray(1),opts)") +
      "f.close();"
  );
  group("VideoFrame", frame, {
    prototype: `print(Object.getPrototypeOf(f)===window.VideoFrame.prototype,window.VideoFrame.prototype.constructor===window.VideoFrame);f.close();`,
    allocationSize: `print(f.allocationSize(),f.allocationSize({rect:{x:1,y:0,width:1,height:2}}));${reject("f.allocationSize({rect:{width:3,height:2}})")}f.close();`,
    clone: `const other=f.clone();f.close();print(other!==f,other.timestamp,other.codedWidth,other.format);other.close();`,
    close: `f.close();f.close();print(f.codedWidth,f.format,f.visibleRect);${reject("f.clone()")}`,
    colorSpace: `print(f.colorSpace instanceof window.VideoColorSpace,f.colorSpace.matrix,f.colorSpace.fullRange);f.close();`
  });
  for (const key of [
    "format",
    "timestamp",
    "duration",
    "codedWidth",
    "codedHeight",
    "displayWidth",
    "displayHeight"
  ]) {
    run(
      "VideoFrame." + key,
      frame + `print(f.${key},Reflect.set(f,'${key}',0));f.close();print(f.${key});`
    );
  }
  for (const key of ["codedRect", "visibleRect"]) {
    run(
      "VideoFrame." + key,
      init +
        `opts.visibleRect={x:1,y:0,width:1,height:2};const f=new window.VideoFrame(bytes,opts);const r=f.${key}!;print(r.x,r.y,r.width,r.height);f.close();print(f.${key});`
    );
  }
  const copy = `const out=new Uint8Array(f.allocationSize(copyOpts));const layout=await f.copyTo(out,copyOpts);print(layout[0].offset,layout[0].stride,out.join());f.close();`;
  run(
    "VideoFrame.copyTo",
    frame +
      `bytes.fill(0);${reject("await f.copyTo(new Uint8Array(2))")}const copyOpts={};` +
      copy,
    true
  );
  for (const [key, value] of Object.entries({
    format: "'BGRA'",
    layout: "[{offset:3,stride:12}]",
    rect: "{x:0,y:1,width:2,height:1}",
    colorSpace: "'srgb'"
  })) {
    run(
      "VideoFrameCopyToOptions." + key,
      frame +
        `const copyOpts:VideoFrameCopyToOptions={format:'RGBA'};copyOpts.${key}=${value};` +
        copy,
      true
    );
  }
  for (const key of ["offset", "stride"]) {
    run(
      "PlaneLayout." + key,
      frame +
        `const plane:PlaneLayout={offset:0,stride:8};plane.${key}=${key === "offset" ? 2 : 10};const copyOpts={layout:[plane]};` +
        copy,
      true
    );
  }
  for (const [key, value] of Object.entries({
    codedWidth: 1,
    codedHeight: 1,
    displayWidth: 6,
    displayHeight: 8,
    format: "'BGRA'",
    layout: "[{offset:0,stride:8}]",
    timestamp: -20,
    duration: 13,
    visibleRect: "{x:0,y:1,width:2,height:1}",
    colorSpace: "{primaries:'bt709',transfer:'bt709',matrix:'rgb',fullRange:true}"
  })) {
    const setDisplay = key.startsWith("display")
      ? "opts.displayWidth=2;opts.displayHeight=2;"
      : "";
    const layout = key === "layout" ? `opts.codedWidth=1;` : "";
    run(
      "VideoFrameBufferInit." + key,
      init +
        setDisplay +
        layout +
        `opts.${key}=${value};const f=new window.VideoFrame(bytes,opts);print(f.format,f.codedWidth,f.codedHeight,f.displayWidth,f.displayHeight,f.visibleRect!.y,f.timestamp,f.duration,f.colorSpace.transfer);const copyOpts={};` +
        copy,
      true
    );
  }
  for (const [key, value] of Object.entries({
    alpha: "'discard'",
    displayWidth: 8,
    displayHeight: 8,
    duration: 42,
    timestamp: -11,
    visibleRect: "{x:1,y:1,width:1,height:1}"
  })) {
    run(
      "VideoFrameInit." + key,
      frame +
        `const init:VideoFrameInit={displayWidth:2,displayHeight:2};init.${key}=${value};const b=new window.VideoFrame(f,init);print(b.format,b.timestamp,b.duration,b.displayWidth,b.displayHeight,b.visibleRect!.x,b.visibleRect!.width);f.close();b.close();`
    );
  }
}

function colors({ run, group }: Browser) {
  const base = `const c=new window.VideoColorSpace({primaries:'bt709',transfer:'iec61966-2-1',matrix:'rgb',fullRange:true});`;
  run(
    "VideoColorSpace",
    base +
      `print(c instanceof window.VideoColorSpace,Object.prototype.toString.call(c));` +
      reject("Reflect.construct(window.VideoColorSpace,[{matrix:'unsupported'}])")
  );
  group("VideoColorSpace", base, {
    prototype: `print(Object.getPrototypeOf(c)===window.VideoColorSpace.prototype,window.VideoColorSpace.prototype.constructor===window.VideoColorSpace);`,
    toJSON: `const a=c.toJSON();print(a.primaries,a.matrix,a.transfer,a.fullRange);a.fullRange=false;print(c.toJSON().fullRange);`
  });
  for (const [key, value] of Object.entries({
    primaries: "'bt470bg'",
    transfer: "'bt709'",
    matrix: "'bt709'",
    fullRange: false
  })) {
    run(
      "VideoColorSpace." + key,
      base +
        `print(c.${key},new window.VideoColorSpace().${key},Reflect.set(c,'${key}',null));`
    );
    run(
      "VideoColorSpaceInit." + key,
      `const opts:VideoColorSpaceInit={${key}:${value}};const c=new window.VideoColorSpace(opts);opts.${key}=null;print(c.${key},c.toJSON().${key});`
    );
  }
}
