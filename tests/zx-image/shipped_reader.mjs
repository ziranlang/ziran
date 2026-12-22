// Prints one digest of everything a ZX image reader answers: the graphs of the
// images given, its errors for damaged copies of them, and its calculations.
import { createHash } from "node:crypto";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";

const [reader, ...images] = process.argv.slice(2);
installReader(fs.readFileSync(reader));
const digest = createHash("sha256");
let graphs = 0;
let errors = 0;
let operations = 0;
let numeric;
function read(bytes) {
  try {
    const program = decode(bytes);
    numeric ??= program.numeric;
    graphs++;
    digest.update(
      JSON.stringify(program, (key, value) =>
        ArrayBuffer.isView(value) ? Array.from(value) : value
      )
    );
  } catch (error) {
    errors++;
    digest.update(error.message);
  }
}
for (const image of images) {
  const bytes = fs.readFileSync(image);
  read(bytes);
  for (const part of [0.3, 0.6, 0.9]) {
    const at = Math.floor(bytes.length * part);
    read(bytes.subarray(0, at));
    const changed = Uint8Array.from(bytes);
    changed[at] ^= 255;
    read(changed);
  }
}
for (let id = 0; id < 400; id++) {
  const shape = numeric.shape(id);
  digest.update(`${id}:${shape};`);
  if (shape) {
    operations++;
    for (const [x, y] of [
      [0.5, 3],
      [-2.5, 0.1],
      [1e300, 7],
      [NaN, 1],
      [9, -4]
    ]) {
      digest.update(`${numeric.start(id)},${numeric.apply(id, x, y)};`);
    }
  }
}
console.log(`${digest.digest("hex")} ${graphs} ${errors} ${operations}`);
