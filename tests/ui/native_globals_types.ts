const timer: number = setTimeout(
  (name: string, value: number) => {
    const result: string = name + String(value);
    void result;
  },
  5,
  "synthetic",
  42
);
clearTimeout(timer);
clearTimeout(null);
clearTimeout(undefined);
const interval: number = setInterval(() => {}, 10);
clearInterval(interval);
const frame: number = requestAnimationFrame((timestamp) => {
  const value: number = timestamp;
  void value;
});
cancelAnimationFrame(frame);
queueMicrotask(() => {});
const image: number = require("./synthetic.png");
void image;

// @ts-expect-error Timer arguments must match their callback.
setTimeout((value: number) => {}, 1, "wrong");
// @ts-expect-error Timer callbacks must be callable.
setInterval("not a callback", 10);
// @ts-expect-error Cancellation uses a numeric host timer handle.
clearTimeout("not a handle");
// @ts-expect-error Dynamic CommonJS module loading is not a static image asset.
require("some-module");
