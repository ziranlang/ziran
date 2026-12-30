// ImageDecoder: GIF, PNG, WebP and JPEG files, single pictures and animations.
const say = (...v) => console.log(...v);
const err = async (n, f) => {
  try {
    say(n, String(await f()));
  } catch (e) {
    say(n, e.name + ": " + e.message);
  }
};
const b64 = (t) => Uint8Array.from(atob(t), (c) => c.charCodeAt(0));
// a 2x2 GIF of three pictures, written with codes that do not compress
function gif(delays, loops) {
  const out = [
    ...new TextEncoder().encode("GIF89a"),
    2,
    0,
    2,
    0,
    0x81,
    0,
    0,
    255,
    0,
    0,
    0,
    255,
    0,
    0,
    0,
    255,
    0,
    0,
    0
  ];
  if (loops !== undefined)
    out.push(
      0x21,
      0xff,
      11,
      ...new TextEncoder().encode("NETSCAPE2.0"),
      3,
      1,
      loops & 255,
      loops >> 8,
      0
    );
  delays.forEach((d, i) => {
    out.push(0x21, 0xf9, 4, 0, d & 255, d >> 8, 0, 0);
    out.push(0x2c, 0, 0, 0, 0, 2, 0, 2, 0, 0, 2);
    // clear, i,i,i,i, end in 3 bit codes
    let bits = 0,
      n = 0,
      bytes = [];
    for (const c of [4, i, i, 4, i, i, 5]) {
      bits |= c << n;
      n += 3;
      while (n >= 8) {
        bytes.push(bits & 255);
        bits >>= 8;
        n -= 8;
      }
    }
    if (n) bytes.push(bits & 255);
    out.push(bytes.length, ...bytes, 0);
  });
  out.push(0x3b);
  return new Uint8Array(out);
}
const show = async (name, data, type, extra = {}) => {
  let d;
  try {
    d = new ImageDecoder({ data, type, ...extra });
  } catch (e) {
    return say(name, "ctor", e.name, e.message);
  }
  say(
    name,
    d.type,
    d.complete,
    d.tracks.length,
    d.tracks.selectedIndex,
    d.tracks.selectedTrack === null
  );
  await err(name + " ready", () => d.tracks.ready);
  if (type !== "text/plain") await err(name + " completed", () => d.completed);
  say(d.complete, d.tracks.length, d.tracks.selectedIndex);
  const t = d.tracks[0];
  if (t) say(t.animated, t.frameCount, t.repetitionCount, t.selected);
  for (let i = 0; i < (t?.frameCount ?? 1); i++) {
    await err(name + " frame " + i, async () => {
      const { image, complete } = await d.decode({ frameIndex: i });
      const p = new Uint8Array(image.allocationSize({ format: "RGBA" }));
      await image.copyTo(p, { format: "RGBA" });
      const r = [
        complete,
        image.format,
        image.timestamp,
        image.duration,
        image.codedWidth,
        image.codedHeight,
        image.displayWidth,
        image.visibleRect.width,
        JSON.stringify(image.colorSpace),
        p.join()
      ].join(" ");
      image.close();
      return r;
    });
  }
  await err(name + " beyond", () => d.decode({ frameIndex: 9 }));
  return d;
};
const c = new OffscreenCanvas(2, 1),
  x = c.getContext("2d");
x.fillStyle = "#ff0000";
x.fillRect(0, 0, 1, 1);
x.fillStyle = "rgba(0,255,0,0.5)";
x.fillRect(1, 0, 1, 1);
for (const type of ["image/png", "image/webp", "image/jpeg"]) {
  const data = await (await c.convertToBlob({ type })).arrayBuffer();
  if (type === "image/png") await show(type, data, type);
  else {
    const d = await show(type, data, type, { colorSpaceConversion: "default" });
    d?.close();
  }
}
const g = await show("gif", gif([5, 0, 1], 0), "image/gif");
g.tracks[0].selected = false;
say(g.tracks.selectedIndex, g.tracks.selectedTrack);
await err("unselected", () => g.decode());
g.tracks[0].selected = true;
const p1 = g.decode();
const e1 = err("reset", () => p1);
g.reset();
await e1;
const p2 = g.decode();
const e2 = err("closed", () => p2);
g.close();
await e2;
await err("closed decode", () => g.decode());
await err("closed completed", () => g.completed);
await err("closed ready", () => g.tracks.ready);
await err("closed reset", () => g.reset());
await err("closed close", () => g.close());
say(g.type, g.complete, g.tracks.length, g.tracks.selectedIndex);
await show("gif loops", gif([10, 10], 3), "image/gif");
await show("gif once", gif([10, 10]), "image/gif");
await show("gif one", gif([10]), "image/gif");
await show("wrong type", gif([10]), "image/png");
await show("bad", new Uint8Array([1, 2, 3]), "image/png");
await show("text", new Uint8Array([1, 2, 3]), "text/plain");
await show("nothing", new Uint8Array(0), "image/png");
await err("no type", () => new ImageDecoder({ data: new Uint8Array(1) }));
await err("no data", () => new ImageDecoder({ type: "image/png" }));
await err("odd data", () => new ImageDecoder({ type: "image/png", data: "abc" }));
await err("none", () => new ImageDecoder());
await err(
  "half",
  () => new ImageDecoder({ type: "image/png", data: gif([1]), desiredWidth: 2 })
);
await err("empty type", () => new ImageDecoder({ type: "", data: gif([1]) }));
await err("space type", () => new ImageDecoder({ type: "image/ png", data: gif([1]) }));
await err(
  "csc",
  () =>
    new ImageDecoder({ type: "image/png", data: gif([1]), colorSpaceConversion: "x" })
);
await err("new list", () => new ImageTrackList());
await err("new track", () => new ImageTrack());
for (const t of [
  "image/png",
  "image/PNG",
  "image/jpeg",
  "image/jpg",
  "image/gif",
  "image/webp",
  "image/bmp",
  "image/x-icon",
  "image/avif",
  "image/svg+xml",
  "text/plain",
  "x",
  ""
])
  await err("type " + t, () => ImageDecoder.isTypeSupported(t));
// a stream
const whole = gif([10, 20, 30], 0);
let ctl;
const stream = new ReadableStream({
  start(c) {
    ctl = c;
  }
});
const s = new ImageDecoder({ data: stream, type: "image/gif", preferAnimation: true });
ctl.enqueue(whole.slice(0, 75));
await s.tracks.ready;
say("stream", s.complete, s.tracks[0].frameCount, s.tracks[0].animated);
const later = s.decode({ frameIndex: 2 });
ctl.enqueue(whole.slice(75));
ctl.close();
say((await later).image.timestamp);
await s.completed;
say(s.complete, s.tracks[0].frameCount);
const s2 = new ImageDecoder({
  data: new ReadableStream({
    start(c) {
      c.enqueue("x");
    }
  }),
  type: "image/gif"
});
await err("odd chunk", () => s2.completed);
await err("odd ready", () => s2.tracks.ready);
const s3 = new ImageDecoder({
  data: new ReadableStream({
    start(c) {
      c.error(new Error("no"));
    }
  }),
  type: "image/gif"
});
await err("bad stream", () => s3.completed);
await err("bad stream", () => s3.tracks.ready);
const buf = gif([1]).buffer;
const moved = new ImageDecoder({ data: buf, type: "image/gif", transfer: [buf] });
say(buf.byteLength);
await moved.completed;
await err(
  "moved twice",
  () => new ImageDecoder({ data: buf, type: "image/gif", transfer: [buf] })
);
say(
  Object.getOwnPropertyNames(ImageDecoder.prototype).join(),
  Object.getOwnPropertyNames(ImageTrackList.prototype).join(),
  Object.getOwnPropertyNames(ImageTrack.prototype).join(),
  ImageDecoder.length,
  ImageDecoder.isTypeSupported.length
);
