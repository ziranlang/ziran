// MediaRecorder: which types there are, what the options do, and the order of events.
const say = (...v) => console.log(...v);
const err = async (n, f) => {
  try {
    say(n, String(await f()));
  } catch (e) {
    say(n, e.name + ": " + e.message);
  }
};
for (const t of [
  "video/webm",
  "audio/webm",
  "video/webm;codecs=vp8",
  'video/webm;codecs="vp8,opus"',
  'video/webm; codecs="vp8, opus"',
  "video/webm;codecs=vp9",
  "video/webm;codecs=vp09.00.10.08",
  "video/webm;codecs=opus",
  "audio/webm;codecs=opus",
  "audio/webm;codecs=vp8",
  "audio/webm;codecs=pcm",
  "audio/ogg",
  "video/x-matroska;codecs=vp8",
  "VIDEO/WEBM;CODECS=VP8",
  "video/webm;codecs=foo",
  "video/mp4",
  "webm",
  "video/webm;codecs=vp8,vp9"
])
  say(
    t,
    MediaRecorder.isTypeSupported(t),
    window.MediaSource?.isTypeSupported(t),
    document.createElement("video").canPlayType(t) + "|"
  );
const canvas = document.createElement("canvas");
canvas.width = 64;
canvas.height = 32;
document.body.append(canvas);
const g = canvas.getContext("2d");
g.fillStyle = "#ff0000";
g.fillRect(0, 0, 64, 32);
await err("no args", () => new MediaRecorder());
await err("odd arg", () => new MediaRecorder({}));
await err("empty stream", () => {
  const r = new MediaRecorder(new MediaStream());
  r.start();
});
const s = canvas.captureStream(20);
for (const o of [
  {},
  { bitsPerSecond: 50000 },
  { bitsPerSecond: 300000 },
  { audioBitsPerSecond: 1, videoBitsPerSecond: 1 },
  { bitsPerSecond: 700000, audioBitsPerSecond: 96000 },
  { audioBitsPerSecond: 1e9 },
  { audioBitrateMode: "constant" },
  { videoKeyFrameIntervalDuration: 100 },
  { bitsPerSecond: 1e7 }
]) {
  const r = new MediaRecorder(s, o);
  say(
    JSON.stringify(o),
    r.audioBitsPerSecond,
    r.videoBitsPerSecond,
    r.audioBitrateMode,
    r.mimeType + "|"
  );
}
const log = [];
const r = new MediaRecorder(s);
for (const t of ["start", "stop", "pause", "resume", "error", "dataavailable"])
  r.addEventListener(t, (e) =>
    log.push(
      t +
        ":" +
        r.state +
        ":" +
        e.constructor.name +
        (e.data
          ? ":" + e.data.type + ":" + (e.data.size > 0) + ":" + (e.timecode >= 0)
          : "") +
        ":" +
        r.mimeType
    )
  );
const draw = setInterval(() => {
  g.fillStyle = g.fillStyle === "#ff0000" ? "#00ff00" : "#ff0000";
  g.fillRect(0, 0, 64, 32);
}, 50);
r.start();
say(r.mimeType + "|");
await new Promise((ok) => setTimeout(ok, 500));
r.requestData();
r.pause();
await new Promise((ok) => setTimeout(ok, 100));
r.resume();
await new Promise((ok) => setTimeout(ok, 300));
r.stop();
say(r.state, r.mimeType + "|");
await new Promise((ok) => setTimeout(ok, 300));
say(log.join("\n"));
log.length = 0;
await err("start 2", () => r.start(-1));
await err("start 2", () => r.start(100));
await new Promise((ok) => setTimeout(ok, 450));
s.getTracks()[0].stop();
await new Promise((ok) => setTimeout(ok, 300));
say(r.state);
say(log.join("\n").replace(/([^\n]*dataav[^\n]*\n)+/, "D\n"));
clearInterval(draw);
await err("ended", () => new MediaRecorder(s).start());
const s2 = canvas.captureStream(20);
const r3 = new MediaRecorder(s2, { mimeType: "audio/webm" });
say(r3.mimeType);
await err("audio only", () => r3.start());
say(r3.state);
say(Object.getOwnPropertyNames(MediaRecorder.prototype).join());
