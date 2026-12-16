import { readFileSync } from "node:fs";

const [path, calls, scans, rounds] = process.argv.slice(2);
const { instance } = await WebAssembly.instantiate(readFileSync(path));
const { workload, memory } = instance.exports;
for (let i = 0; i < Number(rounds); i++) {
  const start = performance.now();
  const address = workload(Number(calls), Number(scans));
  const elapsed = performance.now() - start;
  const values = new Float64Array(memory.buffer, address, 7);
  process.stdout.write(values.join("\n") + "\n");
  process.stderr.write(elapsed.toFixed(6) + "\n");
}
