// The program's own clock starts at 0, and with timeOrigin it is the time of day.
const { timeOrigin } = performance;
console.log(
  typeof timeOrigin,
  timeOrigin > 1.6e12,
  timeOrigin === performance.timeOrigin
);
console.log(performance.now() >= 0, performance.now() < 60000);
console.log(Math.abs(timeOrigin + performance.now() - Date.now()) < 1000);
requestAnimationFrame((time) => {
  console.log(time > 0, Math.abs(time - performance.now()) < 1000);
});
