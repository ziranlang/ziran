// node --experimental-transform-types tests/coverage/three/binding-bench.ts
// ZX, five 65,536-frame rounds, with all 327,685 output slots checked.
// 21839f1 [76,93,72,81,89] ms. Bound dispatch [65,71,61,74,70] ms,
// repeat [70,78,75,104,106] ms. Host load affects these short samples.
import * as THREE from "three";
import { deepStrictEqual } from "node:assert";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

// Playback keeps each binding alive across frames. Record every write through
// the public getter, including the untouched slot before the destination.
function sampleBindings() {
  const object = new THREE.Object3D();
  const path = new THREE.PropertyBinding(object, ".position[x]");
  path.bind();
  const input: number[] = [];
  for (let i = 0; i < 65536; i++) {
    input.push(((i * 997) % 1021) / 8 - 16);
  }
  const times: number[] = [],
    output: number[][] = [];
  for (let round = 0; round < 5; round++) {
    const values = [-1];
    const start = Date.now();
    for (let i = 0; i < input.length; i++) {
      path.setValue(input, i);
      path.getValue(values, i + 1);
    }
    times.push(Date.now() - start);
    output.push(values);
  }
  return { times, output };
}

const source = fs.readFileSync(new URL(import.meta.url), "utf8");
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-binding-"));
try {
  const src = path.join(dir, "main.ts");
  fs.writeFileSync(
    src,
    `import {print} from 'ziran';import * as THREE from '${process.cwd()}/modules/three/three.ts';\n${source.slice(source.indexOf("function sampleBindings("), source.indexOf("const source"))}\nexport function main(){print(JSON.stringify(sampleBindings()));}`
  );
  const match = JSON.parse(
    execFileSync("./ziran", ["run", src], {
      encoding: "utf8",
      maxBuffer: 8 * 1024 * 1024
    })
  );
  deepStrictEqual(match.output, sampleBindings().output);
  console.log(
    "PropertyBinding",
    match.output.flat().length,
    "exact values",
    match.times,
    "ms"
  );
} finally {
  fs.rmSync(dir, { recursive: true });
}
