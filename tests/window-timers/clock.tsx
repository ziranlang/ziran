// The clock belongs to the timers and needs no HTML document either.
const start = performance.now();
console.log(start >= 0 ? "clock runs" : "clock stands");

export default (
  <window title="Timers" w={300} h={200}>
    <main>Timers</main>
  </window>
);
