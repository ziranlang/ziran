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
  return result;
}
