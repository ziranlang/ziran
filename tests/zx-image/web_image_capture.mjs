// ImageCapture: single pictures of what a canvas track shows.
const c = document.createElement("canvas");
c.width = 32;
c.height = 24;
const x = c.getContext("2d");
const paint = () => {
  x.fillStyle = "red";
  x.fillRect(0, 0, 32, 24);
};
paint();
const t = c.captureStream(30).getVideoTracks()[0];
const timer = setInterval(paint, 20);
const ic = new ImageCapture(t);
const say = async (n, f) => {
  try {
    console.log(n, await f());
  } catch (e) {
    console.log(n, "threw", e.name, e.message);
  }
};
await say(
  "names",
  () => Object.getOwnPropertyNames(ImageCapture.prototype).join() + ImageCapture.length
);
await say("photo", async () => {
  const b = await ic.takePhoto();
  const i = await createImageBitmap(b);
  return [b.type, b.size > 0, i.width, i.height].join();
});
await say("sized", async () => {
  const b = await ic.takePhoto({ imageWidth: 16, imageHeight: 12 });
  const i = await createImageBitmap(b);
  return [b.type, i.width, i.height].join();
});
await say("light", async () => (await ic.takePhoto({ fillLightMode: "flash" })).type);
await say("badlight", async () => (await ic.takePhoto({ fillLightMode: "x" })).type);
await say(
  "caps",
  async () =>
    JSON.stringify(await ic.getPhotoCapabilities()) +
    Object.prototype.toString.call(await ic.getPhotoCapabilities())
);
await say("settings", async () => JSON.stringify(await ic.getPhotoSettings()));
await say("frame", async () => {
  const f = await ic.grabFrame();
  return [f.width, f.height, f.constructor.name].join();
});
await say("none", () => new ImageCapture());
await say("wrong", () => new ImageCapture({}));
await say("call", () => ImageCapture(t));
await say("receiver", () => ImageCapture.prototype.grabFrame.call({}));
await say("getter", () =>
  Object.getOwnPropertyDescriptor(ImageCapture.prototype, "track").get.call({})
);
const two = Promise.allSettled([ic.grabFrame(), ic.grabFrame()]);
await say("two", async () => (await two).map((r) => r.status).join());
clearInterval(timer);
t.stop();
await say("ended", () => ic.takePhoto());
await say("endedFrame", () => ic.grabFrame());
await say("endedCaps", async () => JSON.stringify(await ic.getPhotoCapabilities()));
await say("endedSettings", async () => JSON.stringify(await ic.getPhotoSettings()));
await say("newEnded", () => new ImageCapture(t).track.readyState);
