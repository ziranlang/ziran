// WebM files in media elements, whole ones and those that a MediaSource puts together.
const FILE =
  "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";
const say = (...v) => console.log(...v);
const err = async (n, f) => {
  try {
    say(n, String(await f()));
  } catch (e) {
    say(n, e.name + ": " + e.message);
  }
};
const file = Uint8Array.from(atob(FILE), (c) => c.charCodeAt(0));
const wait = (ms) => new Promise((ok) => setTimeout(ok, ms));
const until = (o, t) => new Promise((ok) => o.addEventListener(t, ok, { once: true }));
const types =
  "loadstart durationchange loadedmetadata resize loadeddata canplay canplaythrough progress suspend play playing waiting pause seeking seeked ended emptied abort error stalled".split(
    " "
  );
const log = [];
const watch = (v) =>
  types.forEach((t) =>
    v.addEventListener(t, () =>
      log.push(t + (/meta|data$|canplay|ended|play|wait/.test(t) ? v.readyState : ""))
    )
  );
const flush = (n) => {
  say(n, log.join(" "));
  log.length = 0;
};
const ranges = (r) =>
  Array.from(
    { length: r.length },
    (_, i) => r.start(i).toFixed(3) + "-" + r.end(i).toFixed(3)
  ).join();
const c = document.createElement("canvas");
c.width = 64;
c.height = 32;
const g = c.getContext("2d", { willReadFrequently: true });
const pixel = (v) => {
  g.clearRect(0, 0, 64, 32);
  g.drawImage(v, 0, 0);
  return Array.from(g.getImageData(30, 15, 1, 1).data, (x) =>
    Math.round(x / 64)
  ).join();
};
const v = document.createElement("video");
v.muted = true;
watch(v);
v.src = URL.createObjectURL(new Blob([file], { type: "video/webm" }));
await until(v, "canplaythrough");
await wait(100);
flush("load");
say(
  v.duration,
  v.videoWidth,
  v.videoHeight,
  ranges(v.buffered),
  ranges(v.seekable),
  v.networkState,
  v.readyState,
  pixel(v),
  v.paused,
  v.currentTime
);
for (const t of [0.25, 0.55, 0.95, 0.05]) {
  v.currentTime = t;
  await until(v, "seeked");
  say("at", t, v.currentTime, pixel(v));
}
flush("seek");
await v.play();
say(v.paused);
const from = performance.now();
await until(v, "ended");
const took = performance.now() - from;
say(took > 700 && took < 1400, v.currentTime, v.ended, v.paused, pixel(v));
flush("play");
const q = v.getVideoPlaybackQuality();
say(q.totalVideoFrames > 5, q.droppedVideoFrames, ranges(v.played));
v.loop = true;
await v.play();
say(v.currentTime < 0.2);
v.pause();
v.loop = false;
flush("loop");
let n = 0;
const frame = new Promise((ok) =>
  v.requestVideoFrameCallback((now, m) =>
    ok([m.width, m.height, typeof m.presentedFrames, m.mediaTime.toFixed(1)].join())
  )
);
v.currentTime = 0.72;
say(await frame);
v.src = URL.createObjectURL(new Blob([file.slice(0, 100)], { type: "video/webm" }));
await until(v, "error");
say(v.error.code, v.networkState, v.readyState, v.videoWidth, v.duration);
flush("bad");
const a = document.createElement("audio");
watch(a);
a.src = URL.createObjectURL(new Blob([file]));
await until(a, "canplay");
say(a.duration);
// media source
const mlog = [];
const m = new MediaSource();
for (const t of ["sourceopen", "sourceended", "sourceclose"])
  m.addEventListener(t, () => mlog.push(t));
for (const l of ["sourceBuffers", "activeSourceBuffers"])
  for (const t of ["addsourcebuffer", "removesourcebuffer"])
    m[l].addEventListener(t, () => mlog.push(l + ":" + t));
const mflush = (n) => {
  say(n, mlog.join(" "));
  mlog.length = 0;
};
await err("closed", () => m.addSourceBuffer("video/webm"));
await err("closed", () => {
  m.duration = 1;
});
await err("closed", () => m.endOfStream());
say(m.duration, m.readyState);
const w = document.createElement("video");
w.muted = true;
watch(w);
const url = URL.createObjectURL(m);
w.src = url;
say(w.readyState, m.readyState);
await until(m, "sourceopen");
say(w.readyState, w.networkState, m.readyState);
await err("no codecs", () => m.addSourceBuffer("video/webm"));
await err("empty", () => m.addSourceBuffer(""));
await err("none", () => m.addSourceBuffer());
const sb = m.addSourceBuffer('video/webm; codecs="vp8, opus"');
for (const t of ["updatestart", "update", "updateend", "error", "abort"])
  sb.addEventListener(t, () => mlog.push(t + ":" + sb.updating));
say(m.duration, m.activeSourceBuffers.length);
mflush("added");
const first = file.indexOf(0x1f, 100); // the first cluster
let k1 = 0;
for (let i = 0; i < file.length - 4; i++)
  if (
    file[i] === 0x1f &&
    file[i + 1] === 0x43 &&
    file[i + 2] === 0xb6 &&
    file[i + 3] === 0x75
  ) {
    if (!k1) k1 = i;
    else {
      var k2 = i;
      break;
    }
  }
sb.appendBuffer(file.slice(0, k1));
await until(sb, "updateend");
await wait(50);
say(
  m.duration,
  w.readyState,
  w.videoWidth,
  sb.buffered.length,
  m.activeSourceBuffers.length
);
mflush("init");
flush("init");
await err("busy", () => {
  sb.appendBuffer(new Uint8Array(1));
  sb.appendBuffer(new Uint8Array(1));
});
sb.abort();
await wait(20);
mflush("aborted");
sb.appendBuffer(file.slice(k1, k2));
await until(sb, "updateend");
await wait(50);
say(
  w.readyState,
  ranges(sb.buffered),
  ranges(w.buffered),
  ranges(w.seekable),
  pixel(w)
);
mflush("media");
flush("media");
await w.play();
await wait(900);
say(w.currentTime > 0.4 && w.currentTime < 0.56, w.paused, w.readyState);
flush("starved");
sb.appendBuffer(file.slice(k2));
await until(sb, "updateend");
m.endOfStream();
say(m.duration.toFixed(2), ranges(sb.buffered));
if (!w.ended) await until(w, "ended");
say(w.currentTime.toFixed(2), pixel(w));
mflush("end");
flush("end");
await err("remove", () => sb.remove(0, 0.5));
if (sb.updating) await until(sb, "updateend");
say(m.readyState, ranges(sb.buffered));
mflush("removed");
flush("removed");
await err("dur", () => {
  m.duration = 0.2;
});
await err("offset", () => {
  sb.timestampOffset = 1;
});
sb.appendBuffer(file.slice(k1, k2));
await until(sb, "updateend");
say(ranges(sb.buffered), m.duration.toFixed(2));
sb.timestampOffset = 0;
sb.appendWindowStart = 0.1;
sb.appendWindowEnd = 0.3;
sb.appendBuffer(file.slice(k1, k2));
await until(sb, "updateend");
say(ranges(sb.buffered));
mlog.length = 0;
sb.appendWindowStart = 0;
sb.appendWindowEnd = Infinity;
sb.mode = "sequence";
sb.appendBuffer(file.slice(k1, k2));
await until(sb, "updateend");
say(ranges(sb.buffered), sb.timestampOffset.toFixed(2));
mlog.length = 0;
sb.appendBuffer(new Uint8Array(200).fill(7));
await wait(100);
say(m.readyState, w.error?.code, sb.updating);
mflush("garbage");
flush("garbage");
w.removeAttribute("src");
w.load();
await wait(50);
say(m.readyState, m.sourceBuffers.length, w.readyState, w.networkState);
mflush("closed");
flush("closed");
await err("revoked", async () => {
  const x = document.createElement("video");
  x.src = url;
  await new Promise((ok) => {
    m.addEventListener("sourceopen", ok, { once: true });
    x.addEventListener("error", ok);
  });
  return m.readyState;
});
