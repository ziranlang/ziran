// Opus, VP8 and VP9 through encoders and decoders, with the timing Chromium gives.
const sound = (sampleRate, numberOfFrames, numberOfChannels) =>
  new AudioData({
    format: "f32",
    sampleRate,
    numberOfFrames,
    numberOfChannels,
    timestamp: 1000,
    data: new Float32Array(numberOfFrames * numberOfChannels).map(
      (_, i) => 0.5 * Math.sin(i / 8)
    )
  });
const times = (chunks) =>
  chunks.map((c) => `${c.type}@${c.timestamp}+${c.duration}`).join(" ");
const error = (e) => print("error", e.name);

for (const [sampleRate, frames, numberOfChannels] of [
  [48000, 2400, 1],
  [24000, 1000, 2],
  [44100, 2000, 1]
]) {
  const chunks = [];
  let config;
  const encoder = new AudioEncoder({
    output(chunk, meta) {
      chunks.push(chunk);
      config ??= meta.decoderConfig;
    },
    error
  });
  encoder.configure({ codec: "opus", sampleRate, numberOfChannels });
  encoder.encode(sound(sampleRate, frames, numberOfChannels));
  await encoder.flush();
  print(times(chunks), new Uint8Array(config.description).join());
  const decoded = [];
  const decoder = new AudioDecoder({
    output: (d) => decoded.push(`${d.timestamp}/${d.numberOfFrames}/${d.sampleRate}`),
    error
  });
  decoder.configure(config);
  chunks.forEach((c) => decoder.decode(c));
  await decoder.flush();
  print(decoded.join(" "));
}

const canvas = new OffscreenCanvas(32, 16);
const context = canvas.getContext("2d");
for (const codec of ["vp8", "vp09.00.10.08"]) {
  for (const scalabilityMode of [undefined, "L1T2", "L1T3"]) {
    context.fillStyle = "rgb(200,40,10)";
    context.fillRect(0, 0, 32, 16);
    const chunks = [];
    const layers = [];
    let config;
    const encoder = new VideoEncoder({
      output(chunk, meta) {
        chunks.push(chunk);
        layers.push(meta.svc?.temporalLayerId);
        config ??= meta.decoderConfig;
      },
      error
    });
    encoder.configure({
      codec,
      width: 32,
      height: 16,
      bitrate: 200000,
      scalabilityMode
    });
    for (let i = 0; i < 4; i++) {
      const frame = new VideoFrame(canvas, {
        timestamp: i * 33333 + 7,
        duration: 33333
      });
      encoder.encode(frame);
      frame.close();
    }
    await encoder.flush();
    context.clearRect(0, 0, 32, 16);
    let shown = 0;
    const decoder = new VideoDecoder({
      output(frame) {
        shown++;
        context.drawImage(frame, 0, 0);
        frame.close();
      },
      error
    });
    decoder.configure(config);
    chunks.forEach((c) => decoder.decode(c));
    await decoder.flush();
    const near = [...context.getImageData(5, 5, 1, 1).data].every(
      (v, i) => Math.abs(v - [200, 40, 10, 255][i]) < 6
    );
    print(times(chunks), config.codec, layers.join(), shown, near);
  }
}

const attempt = async (name, run) => {
  try {
    print(name, await run());
  } catch (e) {
    print(name, e.name);
  }
};
const video = new VideoDecoder({ output() {}, error });
await attempt("not configured", () => video.flush());
video.configure({ codec: "vp8" });
const chunk = (type) =>
  new EncodedVideoChunk({ type, timestamp: 0, data: new Uint8Array(4) });
await attempt("no key frame", () => video.decode(chunk("delta")));
video.decode(chunk("key"));
await attempt("broken", () => video.flush());
print(video.state);
await attempt("closed", () => video.close());
const stopped = new VideoDecoder({ output() {}, error });
stopped.configure({ codec: "vp8" });
const waiting = stopped.flush();
stopped.reset();
await attempt("reset", () => waiting);
