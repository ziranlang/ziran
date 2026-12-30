// Sound from one live context to another at a different rate, without speakers.
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const from = new AudioContext();
const to = new AudioContext({ sampleRate: 44100 });
const tone = from.createOscillator();
tone.frequency.value = 440;
const out = from.createMediaStreamDestination();
tone.connect(out);
tone.start();
const track = out.stream.getAudioTracks()[0];
print(track.kind, track.readyState, track.getSettings().sampleRate);
const heard = to.createAnalyser();
heard.fftSize = 2048;
to.createMediaStreamSource(out.stream).connect(heard);
let ended = 0;
const short = from.createBufferSource();
short.buffer = from.createBuffer(1, 4800, 48000);
short.connect(out);
short.onended = () => ended++;
short.start();
await wait(500);
const samples = new Float32Array(2048);
heard.getFloatTimeDomainData(samples);
const peak = Math.max(...samples);
const waves = samples.filter((v, i) => i && samples[i - 1] < 0 && v >= 0).length;
print(peak > 0.95 && peak < 1.01, waves === 20 || waves === 21, ended);
track.enabled = false;
await wait(300);
heard.getFloatTimeDomainData(samples);
print(samples.every((v) => v === 0));
await from.suspend();
const at = from.currentTime;
await wait(50);
print(from.state, from.currentTime === at);
await from.resume();
print(from.state);
await from.close();
await to.close();
print(from.state, to.state);
try {
  await from.resume();
} catch (e) {
  print(e.name);
}
