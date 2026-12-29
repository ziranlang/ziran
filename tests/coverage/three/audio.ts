import * as THREE from "three";

// The host owns the audio graph. This recording context has the Web Audio
// node interface, so r180 and the portable entry must issue the same commands.
export function audio() {
  const result: any = {};
  const calls: any[] = [];
  let serial = 0;
  // Adding zero turns a rounded negative zero into the zero JSON reports.
  const rounded = (value: number) => Math.round(value * 1e6) / 1e6 + 0;
  const param = (owner: string, name: string, value: number) => {
    const item: any = { value };
    item.setTargetAtTime = (target: number, time: number, constant: number) => {
      item.value = target;
      calls.push([owner, name, target, time, constant]);
    };
    item.linearRampToValueAtTime = (target: number, time: number) => {
      item.value = target;
      calls.push([owner, name, rounded(target), time >= 0]);
    };
    return item;
  };
  const node = (kind: string) => {
    const item: any = { name: kind + serial++ };
    item.connect = (target: any) => {
      calls.push([item.name, "connect", target.name]);
    };
    item.disconnect = (target: any) => {
      calls.push([item.name, "disconnect", target.name]);
    };
    return item;
  };
  const host: any = { currentTime: 4, destination: node("destination") };
  host.listener = {
    setPosition: (x: number, y: number, z: number) => {
      calls.push(["listener", "position", rounded(x), rounded(y), rounded(z)]);
    },
    setOrientation: (
      x: number,
      y: number,
      z: number,
      upX: number,
      upY: number,
      upZ: number
    ) => {
      calls.push([
        "listener",
        "orientation",
        rounded(x),
        rounded(y),
        rounded(z),
        rounded(upX),
        rounded(upY),
        rounded(upZ)
      ]);
    }
  };
  host.createGain = () => {
    const item = node("gain");
    item.gain = param(item.name, "gain", 1);
    return item;
  };
  host.createBufferSource = () => {
    const item = node("source");
    item.detune = param(item.name, "detune", 0);
    item.playbackRate = param(item.name, "playbackRate", 1);
    item.start = (when: number, offset: number, duration: any) => {
      calls.push([item.name, "start", when, offset, duration === undefined]);
    };
    item.stop = (when?: number) => {
      calls.push([item.name, "stop", when === undefined ? "now" : when]);
    };
    return item;
  };
  host.createMediaElementSource = (element: any) => {
    const item = node("element");
    item.element = element;
    return item;
  };
  host.createMediaStreamSource = (stream: any) => {
    const item = node("stream");
    item.stream = stream;
    return item;
  };
  host.createPanner = () => {
    const item = node("panner");
    const axes = ["positionX", "positionY", "positionZ"];
    const facing = ["orientationX", "orientationY", "orientationZ"];
    for (const key of axes.concat(facing)) {
      item[key] = param(item.name, key, 0);
    }
    item.refDistance = 1;
    item.maxDistance = 10000;
    item.rolloffFactor = 1;
    item.distanceModel = "inverse";
    return item;
  };
  host.createAnalyser = () => {
    const item = node("analyser");
    item.fftSize = 2048;
    item.frequencyBinCount = 8;
    item.getByteFrequencyData = (data: any) => {
      for (let i = 0; i < data.length; i++) {
        data[i] = (i * 37 + item.fftSize) % 256;
      }
    };
    return item;
  };
  const taken = () => calls.splice(0, calls.length);

  THREE.AudioContext.setContext(host);
  const shared: any = THREE.AudioContext.getContext();
  result.AudioContext = [shared === host, shared.currentTime];

  const listener: any = new THREE.AudioListener();
  const built = taken();
  const band = node("band");
  listener.setFilter(band);
  const filtered = listener.getFilter() === band;
  listener.setMasterVolume(0.25);
  listener.removeFilter();
  listener.position.set(1, 2, 3);
  listener.rotation.set(0, Math.PI / 2, 0);
  listener.updateMatrixWorld();
  result.AudioListener = [
    listener.type,
    listener.isObject3D,
    listener.getInput() === listener.gain,
    built,
    filtered,
    listener.getFilter(),
    listener.getMasterVolume(),
    listener.timeDelta >= 0,
    taken()
  ];

  const sound: any = new THREE.Audio(listener);
  const created = [
    sound.type,
    sound.sourceType,
    sound.hasPlaybackControl,
    sound.getOutput() === sound.gain,
    taken()
  ];
  const clip = { duration: 3 };
  const low = node("low");
  const high = node("high");
  sound.setBuffer(clip).setLoop(true).setLoopStart(0.5).setLoopEnd(2.5);
  sound.setFilters([low, high]);
  sound.offset = 0.25;
  sound.setDetune(100).setPlaybackRate(1.5);
  sound.play(1);
  const again = sound.play();
  const started = [sound.isPlaying, sound.source.loop, sound.source.buffer === clip];
  const playing = taken();
  host.currentTime = 9;
  sound.setVolume(0.5).setPlaybackRate(2).setLoop(false);
  sound.pause();
  const paused = [sound.isPlaying, sound.source.onended, sound.source.loop, taken()];
  sound.play();
  sound.setFilter(low);
  const resumed = taken();
  sound.source.onended();
  const ended = sound.isPlaying;
  sound.stop(2);
  result.Audio = [
    created,
    again === undefined,
    started,
    playing,
    paused,
    resumed,
    ended,
    sound.getFilters().length,
    sound.getFilter() === low,
    sound.getDetune(),
    sound.getPlaybackRate(),
    sound.getLoop(),
    sound.getVolume(),
    taken()
  ];
  const live: any = new THREE.Audio(listener);
  const stream = node("external");
  live.setNodeSource(stream);
  const wired = [live.sourceType, live.hasPlaybackControl, live.source === stream];
  const refused = [live.play(), live.getLoop(), live.setPlaybackRate(3)];
  live.disconnect();
  const tape: any = new THREE.Audio(listener);
  tape.setMediaElementSource({ kind: "video" });
  const feed: any = new THREE.Audio(listener);
  feed.setMediaStreamSource({ kind: "microphone" });
  result.Audio.push(
    wired,
    refused[0] === undefined,
    refused[1],
    refused[2] === undefined,
    live.getPlaybackRate(),
    [tape.sourceType, tape.source.element.kind],
    [feed.sourceType, feed.source.stream.kind],
    taken()
  );

  const voice: any = new THREE.PositionalAudio(listener);
  const mounted = [voice.type, voice.getOutput() === voice.panner, taken()];
  voice.setRefDistance(4).setRolloffFactor(2).setDistanceModel("linear");
  voice.setMaxDistance(60).setDirectionalCone(30, 120, 0.2);
  voice.position.set(-2, 5, 8);
  voice.rotation.set(Math.PI / 2, 0, 0);
  voice.scale.set(2, 2, 2);
  voice.updateMatrixWorld();
  const silent = taken();
  voice.setBuffer(clip).play();
  taken();
  voice.updateMatrixWorld();
  const tracked = taken();
  voice.disconnect();
  result.PositionalAudio = [
    mounted,
    voice.panner.panningModel,
    voice.getRefDistance(),
    voice.getRolloffFactor(),
    voice.getDistanceModel(),
    voice.getMaxDistance(),
    [
      voice.panner.coneInnerAngle,
      voice.panner.coneOuterAngle,
      voice.panner.coneOuterGain
    ],
    silent,
    tracked,
    taken()
  ];

  const meter: any = new THREE.AudioAnalyser(voice, 16);
  const levels: number[] = [];
  const data = meter.getFrequencyData();
  for (let i = 0; i < data.length; i++) {
    levels.push(data[i]);
  }
  result.AudioAnalyser = [
    meter.analyser.fftSize,
    meter.data.length,
    levels,
    meter.getAverageFrequency(),
    taken()
  ];
  // Inspect host commands as well as the public state. No sample is played
  // through the desktop speakers by this trace.
  result["AudioContext.getContext"] = shared === host;
  result["AudioContext.setContext"] = [
    listener.context === host,
    sound.context === host
  ];
  result["AudioListener.instance.context"] = listener.context === shared;
  result["AudioListener.instance.type"] = listener.type;
  result["AudioListener.instance.gain"] = [
    listener.gain.name,
    listener.gain.gain.value
  ];
  result["AudioListener.instance.timeDelta"] = [
    Number.isFinite(listener.timeDelta),
    listener.timeDelta >= 0
  ];
  result["AudioListener.prototype.getInput"] = listener.getInput() === listener.gain;
  const initialFilter = listener.filter;
  result["AudioListener.prototype.setFilter"] = [
    listener.setFilter(low) === listener,
    listener.filter === low,
    taken()
  ];
  result["AudioListener.prototype.getFilter"] = [
    filtered,
    listener.getFilter() === low
  ];
  listener.setFilter(high);
  result["AudioListener.instance.filter"] = [
    initialFilter === null,
    listener.filter === high,
    taken()
  ];
  result["AudioListener.prototype.removeFilter"] = [
    listener.removeFilter() === listener,
    listener.filter === null,
    taken()
  ];
  const previousVolume = listener.getMasterVolume();
  result["AudioListener.prototype.setMasterVolume"] = [
    listener.setMasterVolume(0.8) === listener,
    taken()
  ];
  result["AudioListener.prototype.getMasterVolume"] = [
    previousVolume,
    listener.getMasterVolume()
  ];
  listener.position.set(2, 3, -1);
  listener.updateMatrixWorld();
  result["AudioListener.prototype.updateMatrixWorld"] = taken();

  const cue: any = new THREE.Audio(listener);
  result["Audio.instance.type"] = cue.type;
  result["Audio.instance.listener"] = cue.listener === listener;
  result["Audio.instance.context"] = cue.context === host;
  result["Audio.instance.gain"] = [cue.gain.name, cue.gain !== sound.gain, taken()];
  result["Audio.prototype.getOutput"] = cue.getOutput() === cue.gain;
  result["Audio.instance.hasPlaybackControl"] = [
    cue.hasPlaybackControl,
    live.hasPlaybackControl,
    tape.hasPlaybackControl,
    feed.hasPlaybackControl
  ];
  result["Audio.prototype.setNodeSource"] = [
    live.source === stream,
    live.sourceType,
    live.hasPlaybackControl
  ];
  result["Audio.prototype.setMediaElementSource"] = [
    tape.sourceType,
    tape.source.element.kind,
    tape.hasPlaybackControl
  ];
  result["Audio.prototype.setMediaStreamSource"] = [
    feed.sourceType,
    feed.source.stream.kind,
    feed.hasPlaybackControl
  ];
  const originalBuffer = cue.buffer;
  const originalType = cue.sourceType;
  const originalSource = cue.source;
  const originalOffset = cue.offset;
  const originalDuration = cue.duration;
  const originalAutoplay = cue.autoplay;
  cue.offset = 0.125;
  cue.duration = 1.75;
  cue.autoplay = true;
  result["Audio.prototype.setBuffer"] = [
    cue.setBuffer(clip) === cue,
    cue.buffer === clip,
    cue.isPlaying,
    taken()
  ];
  result["Audio.instance.autoplay"] = [originalAutoplay, cue.autoplay, cue.isPlaying];
  result["Audio.instance.duration"] = [originalDuration === undefined, cue.duration];
  result["Audio.instance.offset"] = [originalOffset, cue.offset];
  result["Audio.instance.buffer"] = [
    originalBuffer === null,
    cue.source.buffer === cue.buffer
  ];
  result["Audio.instance.source"] = [
    originalSource === null,
    cue.source.name,
    cue.source !== sound.source
  ];
  result["Audio.instance.sourceType"] = [
    originalType,
    cue.sourceType,
    tape.sourceType,
    feed.sourceType,
    live.sourceType
  ];
  result["Audio.prototype.setDetune"] = [cue.setDetune(-24) === cue, taken()];
  result["Audio.prototype.getDetune"] = [sound.getDetune(), cue.getDetune()];
  result["Audio.instance.detune"] = [cue.detune, cue.source.detune.value];
  result["Audio.prototype.setPlaybackRate"] = [
    cue.setPlaybackRate(1.25) === cue,
    taken()
  ];
  result["Audio.prototype.getPlaybackRate"] = [
    cue.getPlaybackRate(),
    sound.getPlaybackRate()
  ];
  result["Audio.instance.playbackRate"] = [
    cue.playbackRate,
    cue.source.playbackRate.value
  ];
  result["Audio.prototype.setVolume"] = [cue.setVolume(0.625) === cue, taken()];
  result["Audio.prototype.getVolume"] = [sound.getVolume(), cue.getVolume()];
  result["Audio.prototype.setLoop"] = [cue.setLoop(true) === cue, cue.source.loop];
  result["Audio.prototype.getLoop"] = [sound.getLoop(), cue.getLoop()];
  result["Audio.instance.loop"] = [sound.loop, cue.loop];
  result["Audio.prototype.setLoopStart"] = [
    cue.setLoopStart(0.25) === cue,
    cue.loopStart
  ];
  result["Audio.prototype.setLoopEnd"] = [cue.setLoopEnd(2.25) === cue, cue.loopEnd];
  const firstSource = cue.source;
  host.currentTime = 9.5;
  result["Audio.prototype.pause"] = [
    cue.pause() === cue,
    cue.isPlaying,
    firstSource.onended === null,
    taken()
  ];
  result["Audio.prototype.play"] = [
    cue.play(0.5) === cue,
    cue.source !== firstSource,
    cue.isPlaying,
    taken()
  ];
  result["Audio.instance.loopStart"] = [cue.loopStart, cue.source.loopStart];
  result["Audio.instance.loopEnd"] = [cue.loopEnd, cue.source.loopEnd];
  const chain = [low, high];
  result["Audio.prototype.setFilters"] = [
    cue.setFilters(chain) === cue,
    cue.filters !== chain,
    taken()
  ];
  chain.pop();
  result["Audio.instance.filters"] = [cue.filters.length, cue.filters[1] === high];
  result["Audio.prototype.getFilters"] = [
    cue.getFilters() === cue.filters,
    cue.getFilters().length
  ];
  result["Audio.prototype.setFilter"] = [cue.setFilter(high) === cue, taken()];
  result["Audio.prototype.getFilter"] = [
    cue.getFilter() === high,
    sound.getFilter() === low
  ];
  result["Audio.prototype.disconnect"] = [cue.disconnect() === cue, taken()];
  result["Audio.prototype.connect"] = [cue.connect() === cue, taken()];
  const priorPlaying = cue.isPlaying;
  cue.onEnded();
  result["Audio.prototype.onEnded"] = [priorPlaying, cue.isPlaying];
  result["Audio.instance.isPlaying"] = [
    started[0],
    paused[0],
    ended,
    priorPlaying,
    cue.isPlaying
  ];
  cue.play();
  const restarted = taken();
  result["Audio.prototype.stop"] = [
    restarted,
    cue.stop(0.25) === cue,
    cue.isPlaying,
    taken()
  ];

  result["PositionalAudio.prototype.getOutput"] = voice.getOutput() === voice.panner;
  result["PositionalAudio.instance.panner"] = [
    voice.panner.panningModel,
    voice.panner.name
  ];
  result["PositionalAudio.prototype.getRefDistance"] = voice.getRefDistance();
  result["PositionalAudio.prototype.getMaxDistance"] = voice.getMaxDistance();
  result["PositionalAudio.prototype.getDistanceModel"] = voice.getDistanceModel();
  result["PositionalAudio.prototype.getRolloffFactor"] = voice.getRolloffFactor();
  result["PositionalAudio.prototype.setRefDistance"] = [
    voice.setRefDistance(1.5) === voice,
    voice.panner.refDistance
  ];
  result["PositionalAudio.prototype.setMaxDistance"] = [
    voice.setMaxDistance(330) === voice,
    voice.panner.maxDistance
  ];
  result["PositionalAudio.prototype.setDistanceModel"] = [
    voice.setDistanceModel("exponential") === voice,
    voice.panner.distanceModel
  ];
  result["PositionalAudio.prototype.setRolloffFactor"] = [
    voice.setRolloffFactor(3) === voice,
    voice.panner.rolloffFactor
  ];
  result["PositionalAudio.prototype.setDirectionalCone"] = [
    voice.setDirectionalCone(60, 90, 0.5) === voice,
    voice.panner.coneInnerAngle,
    voice.panner.coneOuterAngle,
    voice.panner.coneOuterGain
  ];
  result["PositionalAudio.prototype.updateMatrixWorld"] = [silent, tracked];
  result["PositionalAudio.prototype.connect"] = [voice.connect() === voice, taken()];
  result["PositionalAudio.prototype.disconnect"] = [
    voice.disconnect() === voice,
    taken()
  ];
  result["AudioAnalyser.instance.analyser"] = [
    meter.analyser.fftSize,
    meter.analyser.frequencyBinCount
  ];
  result["AudioAnalyser.instance.data"] = [meter.data === data, meter.data.length];
  result["AudioAnalyser.prototype.getFrequencyData"] = [
    meter.getFrequencyData() === data,
    levels
  ];
  result["AudioAnalyser.prototype.getAverageFrequency"] = meter.getAverageFrequency();
  const originalAudio: any = new THREE.Audio(listener);
  originalAudio.position.set(4, 2, 1);
  originalAudio.setBuffer(clip).setFilters([low, high]);
  originalAudio
    .setLoop(true)
    .setLoopStart(0.5)
    .setLoopEnd(2.5)
    .setDetune(25)
    .setPlaybackRate(1.5);
  originalAudio.duration = 2;
  originalAudio.offset = 0.25;
  originalAudio.add(new THREE.Group());
  const copiedAudio: any = new THREE.Audio(listener);
  const copySelf = copiedAudio.copy(originalAudio, false) === copiedAudio;
  const clonedAudio = originalAudio.clone();
  originalAudio.filters.pop();
  originalAudio.position.setScalar(0);
  result["Audio.prototype.copy"] = [
    copySelf,
    copiedAudio.children.length,
    copiedAudio.position.toArray(),
    copiedAudio.buffer === clip,
    copiedAudio.filters.length,
    copiedAudio.filters[0] === low,
    copiedAudio.duration,
    copiedAudio.offset,
    copiedAudio.sourceType
  ];
  result["Audio.prototype.clone"] = [
    clonedAudio.children.length,
    clonedAudio.children[0] !== originalAudio.children[0],
    clonedAudio.listener === listener,
    clonedAudio.gain !== originalAudio.gain,
    clonedAudio.buffer === clip,
    clonedAudio.filters !== originalAudio.filters,
    clonedAudio.loop,
    clonedAudio.loopStart,
    clonedAudio.loopEnd,
    clonedAudio.detune,
    clonedAudio.playbackRate,
    clonedAudio.isPlaying
  ];
  return result;
}
