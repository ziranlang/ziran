// Timers must fire while a window is open, with or without an HTML document.
let ticks = 0;
const start = performance.now();
const repeat: any = setInterval(() => {
  ticks++;
  if (ticks === 3) {
    clearInterval(repeat);
    console.log("interval");
    // Three intervals of ten milliseconds have passed since the start.
    const passed = performance.now() - start;
    requestAnimationFrame(() => {
      console.log(passed >= 20 ? "frame" : "clock moved " + passed);
      setTimeout((name: any) => console.log("timeout " + name), 30, "last");
    });
  }
}, 10);
const cancelled: any = setTimeout(() => console.log("cancelled"), 5);
clearTimeout(cancelled);
queueMicrotask(() => console.log("microtask"));

export default (
  <window title="Timers" w={300} h={200}>
    <main>Timers</main>
  </window>
);
