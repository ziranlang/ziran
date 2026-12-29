import type { secureBrowser } from "./secure-browser.ts";

// Build decoder inputs with the matching encoder, including its initialization data.
function pipeline(kind: "Audio" | "Video") {
  const audio = kind === "Audio";
  const input = audio
    ? `const pcm=new Float32Array(960);for(let i=0;i<pcm.length;i++)pcm[i]=0.5*Math.sin(i*Math.PI/24);const input=new window.AudioData({format:'f32',sampleRate:48000,numberOfFrames:960,numberOfChannels:1,timestamp:0,data:pcm});`
    : `const canvas=new window.OffscreenCanvas(32,16);const ctx=canvas.getContext('2d')!;ctx.fillStyle='green';ctx.fillRect(0,0,32,16);const input=new window.VideoFrame(canvas,{timestamp:0,duration:33333});`;
  const config = audio
    ? `{codec:'opus',sampleRate:48000,numberOfChannels:1,bitrate:64000}`
    : `{codec:'vp8',width:32,height:16,bitrate:200000,framerate:30,latencyMode:'realtime',scalabilityMode:'L1T2'}`;
  const start =
    input +
    `const config:${kind}EncoderConfig=${config};const chunks:Encoded${kind}Chunk[]=[];const meta:Encoded${kind}ChunkMetadata[]=[];const errors:string[]=[];const encoder=new window.${kind}Encoder({output:(chunk,info)=>{chunks.push(chunk);meta.push(info!);},error:e=>errors.push(e.name)});try{`;
  const encode = audio
    ? `encoder.encode(input);`
    : `encoder.encode(input,{keyFrame:true});`;
  const encoded =
    start + `encoder.configure(config);` + encode + `await encoder.flush();`;
  const end = `}finally{input.close();if(encoder.state!=='closed')encoder.close();}`;
  const details = audio
    ? `[frame.numberOfFrames,frame.numberOfChannels,frame.sampleRate]`
    : `[frame.codedWidth,frame.codedHeight,frame.timestamp]`;
  const decoder =
    encoded +
    `const frames:number[][]=[];const decoder=new window.${kind}Decoder({output:frame=>{frames.push(${details});frame.close();},error:e=>errors.push(e.name)});try{`;
  const close = `}finally{if(decoder.state!=='closed')decoder.close();}` + end;
  return { start, encoded, end, encode, decoder, close };
}

export function codecPipeline({ group, run }: ReturnType<typeof secureBrowser>) {
  for (const kind of ["Audio", "Video"] as const) {
    const { start, encoded, end, encode, decoder, close } = pipeline(kind);
    for (const direction of ["Encoder", "Decoder"]) {
      const encoding = direction === "Encoder";
      const owner = kind + direction;
      const codec = encoding ? "encoder" : "decoder";
      const action = encoding ? "encode" : "decode";
      const queue = codec + "." + action + "QueueSize";
      const prefix = encoding ? start : decoder;
      const suffix = encoding ? end : close;
      const config = encoding ? "config" : "meta[0].decoderConfig!";
      const configure = `${codec}.configure(${config});`;
      const submit = encoding ? encode : `decoder.decode(chunks[0]);`;
      const flush = `await ${codec}.flush();`;
      const report = encoding
        ? `print(chunks.length>0,chunks[0].type,chunks[0].byteLength>0,errors.length);`
        : `print(frames.length,frames[0].join(','),errors.length);`;
      const observe = `const event=await ready;print(event.type,event.target===${codec},${queue});`;
      const listen = `const ready=new Promise<Event>(resolve=>${codec}.addEventListener('dequeue',resolve,{once:true}));`;
      group(
        owner,
        prefix,
        {
          "": `print(${codec} instanceof window.${owner},${codec}.state,${queue});`,
          prototype: `print(Object.getPrototypeOf(${codec})===window.${owner}.prototype,${codec}.constructor===window.${owner});`,
          configure:
            configure + `print(${codec}.state,${queue});` + submit + flush + report,
          [action]: configure + submit + flush + report,
          [action + "QueueSize"]:
            configure +
            `print(${queue});` +
            submit +
            `print(${queue});` +
            flush +
            `print(${queue});`,
          flush:
            configure + submit + flush + `print(${queue},${codec}.state);` + report,
          reset:
            configure +
            submit +
            `${codec}.reset();print(${codec}.state,${queue});` +
            configure +
            submit +
            flush +
            report,
          close:
            configure +
            `${codec}.close();print(${codec}.state);try{${configure}}catch(e){print((e as Error).name);}`,
          state:
            `print(${codec}.state);` +
            configure +
            `print(${codec}.state);${codec}.reset();print(${codec}.state);${codec}.close();print(${codec}.state);`,
          addEventListener: configure + listen + submit + flush + observe,
          removeEventListener:
            configure +
            `let calls=0;const handler=()=>calls++;${codec}.addEventListener('dequeue',handler);${codec}.removeEventListener('dequeue',handler);` +
            listen +
            submit +
            flush +
            observe +
            `print(calls);`,
          ondequeue:
            configure +
            `const ready=new Promise<Event>(resolve=>{${codec}.ondequeue=resolve;});` +
            submit +
            flush +
            observe +
            `${codec}.ondequeue=null;print(${codec}.ondequeue===null);`,
          isConfigSupported: `const supported=await window.${owner}.isConfigSupported(${config});const bad=await window.${owner}.isConfigSupported({...${config},codec:'invalid'});print(supported.supported,bad.supported);`
        },
        suffix
      );
      run(
        owner + "EventMap.dequeue",
        prefix +
          configure +
          listen +
          submit +
          flush +
          `const event:${owner}EventMap['dequeue']=await ready;print(event.type,event.isTrusted,event.bubbles);` +
          suffix
      );
      run(owner + "Init.output", prefix + configure + submit + flush + report + suffix);
      run(
        owner + "Init.error",
        prefix +
          `${codec}.configure({...${config},codec:'invalid'});try{await ${codec}.flush();}catch(e){print((e as Error).name);}print(${codec}.state,errors.join(','));` +
          suffix
      );
      group(
        owner + "Support",
        prefix + `const support=await window.${owner}.isConfigSupported(${config});`,
        {
          config: `print(support.config!.codec,support.config!==${config});`,
          supported: `print(support.supported,support.config!.codec);`
        },
        suffix
      );
    }
    run(
      "Encoded" + kind + "ChunkMetadata.decoderConfig",
      encoded +
        `const actual=meta[0].decoderConfig!;print(actual.codec,${kind === "Audio" ? "actual.sampleRate,actual.numberOfChannels" : "actual.codedWidth,actual.codedHeight"});` +
        end
    );
    if (kind === "Video") {
      run(
        "VideoEncoderEncodeOptions.keyFrame",
        encoded + `print(chunks[0].type,chunks[0].timestamp);` + end
      );
      run(
        "EncodedVideoChunkMetadata.svc",
        encoded + `print(typeof meta[0].svc,meta[0].svc!.temporalLayerId);` + end
      );
      run(
        "SvcOutputMetadata.temporalLayerId",
        encoded +
          `const second=new window.VideoFrame(input,{timestamp:33333});try{encoder.encode(second);await encoder.flush();print(meta[0].svc!.temporalLayerId,meta[1].svc!.temporalLayerId);}finally{second.close();}` +
          end
      );
    }
  }
}
