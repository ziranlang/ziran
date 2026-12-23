// Callbacks of one picture run in order, each with its jobs. One that asks
// again waits for the next picture.
const first = requestAnimationFrame((time) => {
  console.log("first " + (Math.abs(performance.now() - time) < 2000));
  queueMicrotask(() => console.log("job"));
  cancelAnimationFrame(cancelled);
  requestAnimationFrame(() => {
    console.log("next");
    try {
      requestAnimationFrame(1 as any);
    } catch (error) {
      console.log((error as Error).name);
    }
  });
});
requestAnimationFrame(() => {
  console.log("second");
  clearTimeout(first + 2);
});
requestAnimationFrame(() => console.log("third"));
const cancelled = requestAnimationFrame(() => console.log("cancelled"));

export default <window title="Frames" w={100} h={100}></window>;
