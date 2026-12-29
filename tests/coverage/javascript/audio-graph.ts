import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

type Browser = ReturnType<typeof browserProbes>;
const context = `const c=new window.OfflineAudioContext(2,256,8192);`;
const attempt = (body: string) =>
  `try{${body};print('accepted');}catch(err){print((err as Error).name);}`;
// Exact sample boundaries avoid wall clocks and live audio device dependencies.
const render = `const b=await c.startRendering();const data=b.getChannelData(0);for(const i of [0,31,32,64,96,127,128,192,255])print(Math.round(data[i]*10000));`;

export function audioGraph(p: Probes) {
  const browser = browserProbes(p);
  factories(browser);
  parameters(browser);
  spatial(browser);
  filters(browser);
  sources(browser);
}

function factories({ run, group }: Browser) {
  for (const kind of [
    "Analyser",
    "BiquadFilter",
    "BufferSource",
    "ChannelMerger",
    "ChannelSplitter",
    "ConstantSource",
    "Convolver",
    "Delay",
    "DynamicsCompressor",
    "Gain",
    "IIRFilter",
    "Oscillator",
    "Panner",
    "ScriptProcessor",
    "StereoPanner",
    "WaveShaper"
  ]) {
    const owner = kind === "BufferSource" ? "AudioBufferSourceNode" : kind + "Node";
    const args =
      kind === "IIRFilter"
        ? "[1,0.5],[1]"
        : kind === "ScriptProcessor"
          ? "256,1,2"
          : "";
    const options = kind === "IIRFilter" ? ",{feedforward:[1,0.5],feedback:[1]}" : "";
    const factory = `c.create${kind}(${args})`;
    const node =
      kind === "ScriptProcessor" ? factory : `new window.${owner}(c${options})`;
    const scheduled = ["BufferSource", "ConstantSource", "Oscillator"].includes(kind);
    const parent = scheduled ? "AudioScheduledSourceNode" : "AudioNode";
    run(
      "BaseAudioContext.create" + kind,
      context +
        `const n=${factory};print(n instanceof window.${owner},n.context===c,n.numberOfInputs,n.numberOfOutputs,n!==${factory});`
    );
    run(
      owner,
      context +
        `const n=${node};print(n instanceof window.${parent},n.context===c,Object.prototype.toString.call(n));` +
        attempt(`Reflect.construct(window.${owner},[])`)
    );
    run(
      owner + ".prototype",
      context +
        `const n=${factory};const proto=window.${owner}.prototype;print(Object.getPrototypeOf(n)===proto,proto.constructor===window.${owner},Object.getPrototypeOf(proto)===window.${parent}.prototype);`
    );
  }
  const feed =
    context +
    `const src=c.createConstantSource();const gain=c.createGain();src.start();`;
  run(
    "AudioNode.connect",
    feed +
      `print(src.connect(gain)===gain);src.connect(gain);gain.connect(c.destination);print(src.connect(gain.gain)===undefined);` +
      attempt(`src.connect(gain,1)`) +
      attempt(`src.connect(new window.OfflineAudioContext(1,256,8192).destination)`) +
      render,
    true
  );
  run(
    "AudioNode.disconnect",
    feed +
      `src.connect(gain);gain.connect(c.destination);src.disconnect(gain);` +
      attempt("src.disconnect(gain)") +
      render,
    true
  );
  for (const [key, value] of Object.entries({
    channelCount: 1,
    channelCountMode: "'explicit'",
    channelInterpretation: "'discrete'"
  })) {
    run(
      "AudioNodeOptions." + key,
      context +
        `const opts:AudioNodeOptions={${key}:${value}};const n=new window.GainNode(c,opts);print(n.${key},c.createGain().${key});`
    );
  }
  for (const [kind, key] of [
    ["ChannelSplitter", "numberOfOutputs"],
    ["ChannelMerger", "numberOfInputs"]
  ]) {
    run(
      kind + "Options." + key,
      context +
        `const n=new window.${kind}Node(c,{${key}:3});print(n.${key});` +
        attempt(`new window.${kind}Node(c,{${key}:0})`)
    );
  }
  group("BaseAudioContext", context, {
    listener: `print(c.listener===c.listener,c.listener instanceof window.AudioListener,c.listener!==new window.OfflineAudioContext(1,128,8192).listener);`,
    createPeriodicWave: `const wave=c.createPeriodicWave([0,1],[0,0]);print(wave instanceof window.PeriodicWave);${attempt("c.createPeriodicWave([0,1],[0])")}`
  });
  run(
    "BaseAudioContext.decodeAudioData",
    context +
      `const bytes=new ArrayBuffer(8);try{await c.decodeAudioData(bytes);}catch(err){print((err as Error).name,bytes.byteLength);}`,
    true
  );
}

function parameters({ run, group }: Browser) {
  const param = context + `const p=c.createGain().gain;`;
  run(
    "AudioParam",
    param +
      `print(p instanceof window.AudioParam,Object.prototype.toString.call(p));` +
      attempt("Reflect.construct(window.AudioParam,[])")
  );
  group("AudioParam", param, {
    prototype: `print(Object.getPrototypeOf(p)===window.AudioParam.prototype,window.AudioParam.prototype.constructor===window.AudioParam);`,
    value: `print(p.value);p.value=-0.5;print(p.value);${attempt("p.value=Infinity")}`,
    automationRate: `print(p.automationRate);p.automationRate='k-rate';print(p.automationRate);${attempt("c.createDynamicsCompressor().attack.automationRate='a-rate'")}`
  });
  for (const key of ["defaultValue", "minValue", "maxValue"]) {
    run(
      "AudioParam." + key,
      context +
        `const n=c.createStereoPanner().pan;print(n.${key},Reflect.set(n,'${key}',7),n.${key},c.createOscillator().frequency.${key});`
    );
  }
  const schedule =
    context +
    `const n=c.createConstantSource();n.connect(c.destination);n.start();const p=n.offset;p.setValueAtTime(1,0);`;
  for (const [method, args, bad] of [
    ["setValueAtTime", "0.5,64/8192", "1,-1"],
    ["linearRampToValueAtTime", "0,128/8192", "2,-1"],
    ["exponentialRampToValueAtTime", "0.25,128/8192", "0,1"],
    ["setTargetAtTime", "0,32/8192,64/8192", "1,0,-1"],
    [
      "setValueCurveAtTime",
      "new Float32Array([1,0.5,0]),32/8192,128/8192",
      "new Float32Array([1]),1,1"
    ],
    ["cancelAndHoldAtTime", "64/8192", "-1"],
    ["cancelScheduledValues", "64/8192", "-1"]
  ]) {
    const before = method.startsWith("cancel")
      ? "p.linearRampToValueAtTime(0,128/8192);"
      : "";
    run(
      "AudioParam." + method,
      schedule +
        before +
        `print(p.${method}(${args})===p);` +
        attempt(`p.${method}(${bad})`) +
        render,
      true
    );
  }
}

function spatial({ run, group }: Browser) {
  const listener = context + `const n=c.listener;`;
  run(
    "AudioListener",
    listener +
      `print(n instanceof window.AudioListener,Object.prototype.toString.call(n));`
  );
  run(
    "AudioListener.prototype",
    listener +
      `print(Object.getPrototypeOf(n)===window.AudioListener.prototype,window.AudioListener.prototype.constructor===window.AudioListener);`
  );
  for (const [name, setup, axes] of [
    ["AudioListener", listener, ["position", "forward", "up"]],
    ["PannerNode", context + "const n=c.createPanner();", ["position", "orientation"]]
  ] as const) {
    for (const axis of axes) {
      for (const suffix of ["X", "Y", "Z"]) {
        const key = axis + suffix;
        run(
          name + "." + key,
          setup +
            `const p=n.${key};print(p.value,p instanceof window.AudioParam);p.value=0.25;print(n.${key}===p,n.${key}.value);`
        );
        if (name === "PannerNode") {
          run(
            "PannerOptions." + key,
            context +
              `const n=new window.PannerNode(c,{${key}:0.75});print(n.${key}.value);`
          );
        }
      }
    }
    group(name, setup, {
      setPosition: `n.setPosition(-1,2,3);print(n.positionX.value,n.positionY.value,n.positionZ.value);`,
      setOrientation:
        name === "PannerNode"
          ? `n.setOrientation(0,1,0);print(n.orientationX.value,n.orientationY.value,n.orientationZ.value);`
          : `n.setOrientation(1,0,0,0,0,1);print(n.forwardX.value,n.forwardY.value,n.forwardZ.value,n.upX.value,n.upY.value,n.upZ.value);`
    });
  }
}

function filters({ run, group }: Browser) {
  // Read each constructor option through the resulting node. Separately check
  // live setters, including the identity of exposed AudioParam objects.
  const params: Record<string, Record<string, number>> = {
    BiquadFilter: { detune: 100, frequency: 1200, gain: -6, Q: 2 },
    DynamicsCompressor: {
      attack: 0.125,
      knee: 12,
      ratio: 4,
      release: 0.5,
      threshold: -36
    },
    Gain: { gain: 0.25 },
    Delay: { delayTime: 0.5 },
    StereoPanner: { pan: -0.5 },
    ConstantSource: { offset: 0.75 },
    Oscillator: { frequency: 512, detune: 1200 },
    AudioBufferSource: { detune: -1200, playbackRate: 0.5 }
  };
  const fields: Record<string, Record<string, string | number | boolean>> = {
    Analyser: {
      fftSize: 64,
      minDecibels: -85,
      maxDecibels: -15,
      smoothingTimeConstant: 0.25
    },
    BiquadFilter: { type: "'highpass'" },
    Oscillator: { type: "'square'" },
    WaveShaper: { oversample: "'4x'" },
    Panner: {
      coneInnerAngle: 90,
      coneOuterAngle: 180,
      coneOuterGain: 0.25,
      distanceModel: "'linear'",
      maxDistance: 100,
      refDistance: 2,
      rolloffFactor: 0.5,
      panningModel: "'HRTF'"
    },
    AudioBufferSource: { loop: true, loopStart: 0.125, loopEnd: 0.5 }
  };
  for (const table of [params, fields]) {
    for (const [kind, values] of Object.entries(table)) {
      for (const [key, value] of Object.entries(values)) {
        const node = kind + "Node";
        const read = table === params ? ".value" : "";
        run(
          node + "." + key,
          context +
            `const n=new window.${node}(c);const before=n.${key};print(before${read});n.${key}${read}=${value};print(n.${key}${read},before===n.${key});`
        );
        run(
          kind + "Options." + key,
          context +
            `const opts:${kind}Options={${key}:${value}};const n=new window.${node}(c,opts);print(n.${key}${read},new window.${node}(c).${key}${read});`
        );
      }
    }
  }
  run(
    "DelayOptions.maxDelayTime",
    context +
      `const n=new window.DelayNode(c,{maxDelayTime:3});print(n.delayTime.maxValue);` +
      attempt("new window.DelayNode(c,{maxDelayTime:-1})")
  );
  run(
    "DynamicsCompressorNode.reduction",
    context +
      `const n=c.createDynamicsCompressor();print(n.reduction,Reflect.set(n,'reduction',1));`
  );
  const analyser = context + `const n=c.createAnalyser();n.fftSize=32;`;
  run(
    "AnalyserNode.frequencyBinCount",
    analyser +
      `print(n.frequencyBinCount);n.fftSize=256;print(n.frequencyBinCount);` +
      attempt("n.fftSize=90")
  );
  for (const [kind, array] of [
    ["Byte", "Uint8Array"],
    ["Float", "Float32Array"]
  ]) {
    for (const domain of ["Frequency", "TimeDomain"]) {
      const method = "get" + kind + domain + "Data";
      run(
        "AnalyserNode." + method,
        analyser +
          `const a=new ${array}(33);a.fill(9);n.${method}(a);print(a[0],a[15],a[16],a[31],a[32]);const short=new ${array}(1);n.${method}(short);print(short[0]);`
      );
    }
  }
  for (const [owner, create] of [
    ["BiquadFilterNode", "c.createBiquadFilter()"],
    ["IIRFilterNode", "c.createIIRFilter([1,-1],[1,0.5])"]
  ]) {
    run(
      owner + ".getFrequencyResponse",
      context +
        `const n=${create};const f=new Float32Array([-1,256,2048,4097]);const m=new Float32Array(4),phase=new Float32Array(4);n.getFrequencyResponse(f,m,phase);for(let i=0;i<4;i++)print(Math.round(m[i]*1000),Math.round(phase[i]*1000));` +
        attempt("n.getFrequencyResponse(f,m,new Float32Array(1))")
    );
  }
  for (const key of ["feedback", "feedforward"]) {
    run(
      "IIRFilterOptions." + key,
      context +
        `const opts:IIRFilterOptions={feedforward:[1],feedback:[1]};opts.${key}=[1,0.5];const n=new window.IIRFilterNode(c,opts);const m=new Float32Array(1);n.getFrequencyResponse(new Float32Array([0]),m,new Float32Array(1));print(Math.round(m[0]*1000));opts.${key}=[];` +
        attempt("new window.IIRFilterNode(c,opts)")
    );
  }
  const curve = `const a=new Float32Array([-1,0,1]);`;
  run(
    "WaveShaperOptions.curve",
    context +
      curve +
      `const n=new window.WaveShaperNode(c,{curve:a});a[1]=1;print(n.curve![1],n.curve===a);`
  );
  run(
    "WaveShaperNode.curve",
    context +
      curve +
      `const n=c.createWaveShaper();print(n.curve);n.curve=a;print(n.curve!.length,n.curve![2]);n.curve=null;print(n.curve);` +
      attempt("n.curve=new Float32Array(1)")
  );
  const impulse =
    context + `const b=c.createBuffer(1,128,8192);b.getChannelData(0)[0]=1;`;
  group("ConvolverNode", impulse + "const n=c.createConvolver();", {
    buffer: `print(n.buffer);n.buffer=b;print(n.buffer===b);n.buffer=null;print(n.buffer);`,
    normalize: `print(n.normalize);n.normalize=false;print(n.normalize);`
  });
  group("ConvolverOptions", impulse, {
    buffer: `const n=new window.ConvolverNode(c,{buffer:b});print(n.buffer===b);`,
    disableNormalization: `const n=new window.ConvolverNode(c,{disableNormalization:true});print(n.normalize);`
  });
}

function sources({ run, group }: Browser) {
  const src = context + `const n=c.createConstantSource();`;
  run(
    "AudioScheduledSourceNode",
    src +
      `print(n instanceof window.AudioScheduledSourceNode,n instanceof window.AudioNode);` +
      attempt("Reflect.construct(window.AudioScheduledSourceNode,[])")
  );
  run(
    "AudioScheduledSourceNode.prototype",
    src +
      `print(window.AudioScheduledSourceNode.prototype.isPrototypeOf(n),Object.getPrototypeOf(window.AudioScheduledSourceNode.prototype)===window.AudioNode.prototype);`
  );
  run(
    "AudioScheduledSourceNode.start",
    src + `n.connect(c.destination);n.start(32/8192);` + attempt("n.start()") + render,
    true
  );
  run(
    "AudioScheduledSourceNode.stop",
    src +
      attempt("n.stop()") +
      `n.connect(c.destination);n.start();n.stop(64/8192);n.stop(128/8192);` +
      render,
    true
  );
  for (const [owner, make] of [
    ["AudioScheduledSourceNode", "createConstantSource"],
    ["AudioBufferSourceNode", "createBufferSource"],
    ["ConstantSourceNode", "createConstantSource"],
    ["OscillatorNode", "createOscillator"]
  ]) {
    const base =
      context +
      `const n=c.${make}();let count=0;const cb=()=>{count++;};n.addEventListener('ended',cb);`;
    const fire = `n.dispatchEvent(new window.Event('ended'));print(count);`;
    run(owner + ".addEventListener", base + `n.addEventListener('ended',cb);` + fire);
    run(
      owner + ".removeEventListener",
      base + fire + `n.removeEventListener('ended',cb);` + fire
    );
  }
  const end = `n.connect(c.destination);n.start();n.stop(64/8192);await c.startRendering();const ev=await done;print(ev.type,ev.target===n,ev.bubbles);`;
  run(
    "AudioScheduledSourceNode.onended",
    src + `const done=new Promise<Event>(resolve=>n.onended=resolve);` + end,
    true
  );
  run(
    "AudioScheduledSourceNodeEventMap.ended",
    src +
      `const done=new Promise<AudioScheduledSourceNodeEventMap['ended']>(resolve=>n.addEventListener('ended',resolve,{once:true}));` +
      end,
    true
  );
  const samples =
    context + `const b0=c.createBuffer(1,256,8192);b0.getChannelData(0).fill(0.5,64);`;
  run(
    "AudioBufferSourceNode.buffer",
    samples +
      `const n=c.createBufferSource();print(n.buffer);n.buffer=b0;print(n.buffer===b0);` +
      attempt("n.buffer=b0")
  );
  run(
    "AudioBufferSourceOptions.buffer",
    samples +
      `const n=new window.AudioBufferSourceNode(c,{buffer:b0});print(n.buffer===b0,n.buffer!.length);`
  );
  run(
    "AudioBufferSourceNode.start",
    samples +
      `const n=c.createBufferSource();n.buffer=b0;n.connect(c.destination);n.start(32/8192,64/8192,96/8192);` +
      render,
    true
  );
  const wave = context + `const w=new window.PeriodicWave(c,{real:[0,1],imag:[0,0]});`;
  run(
    "PeriodicWave",
    wave +
      `print(w instanceof window.PeriodicWave,Object.prototype.toString.call(w));` +
      attempt("new window.PeriodicWave(c,{real:[0,1],imag:[0]})")
  );
  run(
    "PeriodicWave.prototype",
    wave +
      `print(Object.getPrototypeOf(w)===window.PeriodicWave.prototype,window.PeriodicWave.prototype.constructor===window.PeriodicWave);`
  );
  run(
    "OscillatorNode.setPeriodicWave",
    wave +
      `const n=c.createOscillator();print(n.type);n.setPeriodicWave(w);print(n.type);` +
      attempt("n.type='custom'")
  );
  run(
    "OscillatorOptions.periodicWave",
    wave + `const n=new window.OscillatorNode(c,{periodicWave:w});print(n.type);`
  );
  const play =
    `const n=c.createOscillator();n.frequency.value=512;n.setPeriodicWave(w);n.connect(c.destination);n.start();` +
    render;
  for (const key of ["real", "imag"]) {
    run(
      "PeriodicWaveOptions." + key,
      context + `const w=new window.PeriodicWave(c,{${key}:[0,1]});` + play,
      true
    );
  }
  run(
    "PeriodicWaveConstraints.disableNormalization",
    context +
      `const opts:PeriodicWaveConstraints={disableNormalization:true};const w=c.createPeriodicWave([0,0.5],[0,0],opts);` +
      play,
    true
  );
  const processor = context + `const n=c.createScriptProcessor(512,1,1);`;
  run(
    "ScriptProcessorNode.bufferSize",
    processor +
      `print(n.bufferSize,Reflect.set(n,'bufferSize',128));` +
      attempt("c.createScriptProcessor(300,1,1)")
  );
  const fire = `n.dispatchEvent(new window.AudioProcessingEvent('audioprocess',{inputBuffer:c.createBuffer(1,128,8192),outputBuffer:c.createBuffer(1,256,8192),playbackTime:0.25}));`;
  const on = `const cb=(ev:AudioProcessingEvent)=>print(ev.playbackTime,ev.inputBuffer.length,ev.outputBuffer.length);`;
  group("ScriptProcessorNode", processor + on, {
    addEventListener: `n.addEventListener('audioprocess',cb,{once:true});${fire}${fire}`,
    removeEventListener: `n.addEventListener('audioprocess',cb);${fire}n.removeEventListener('audioprocess',cb);${fire}`,
    onaudioprocess: `n.onaudioprocess=cb;${fire}n.onaudioprocess=null;${fire}`
  });
  run(
    "ScriptProcessorNodeEventMap.audioprocess",
    processor +
      `n.addEventListener('audioprocess',(ev:ScriptProcessorNodeEventMap['audioprocess'])=>print(ev.target===n,ev.inputBuffer.length));` +
      fire
  );
}
