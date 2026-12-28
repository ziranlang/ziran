const row = "info: café ready\n";
const log = "error: start\n" + row.repeat(4096) + "error: stop\n";
let total = 0;
for (let i = 0; i < 256; i++) {
  total += log.indexOf("error:", 1 + (i % 16));
  total += log.lastIndexOf("error:", log.length - 16 - (i % 16));
  if (log.includes("failed")) {
    total++;
  }
}
console.log(total);
