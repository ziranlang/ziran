// Run from the repository root with node tests/coverage/three/transform-bench.ts.
// Local ./ziran run, five rounds in ms, same data and four passes per round.
// 6a0e1be [144,152,152,149,147] to 953e99a [7,7,6,8,7]. All 61,440 coordinates
// matched r180. Timings exclude setup, reset, output and reference evaluation.
// Measures Float32 CPU transforms only. Millisecond resolution limits short runs.
// Normal transforms on 49ff6ff [123,122,122,125,127] to [13,11,10,9,10] ms.
// Position medians varied from 7 to 10 ms on the same machine.
import * as THREE from "three";
import { execFileSync } from "node:child_process";
import { deepStrictEqual } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";

function transform(normals: boolean) {
  const data: number[] = [];
  for (let i = 0; i < 4096; i++) {
    data.push((i % 64) - 32);
    data.push(Math.floor(i / 64) - 32);
    data.push(((i * 17) % 31) / 8);
  }
  const position = new THREE.Float32BufferAttribute(data, 3);
  const matrix = new THREE.Matrix4().set(
    0.75,
    -0.5,
    0.25,
    3,
    0.5,
    0.75,
    -0.25,
    -1,
    0.25,
    0.125,
    1,
    2,
    0,
    0,
    0,
    1
  );
  const normalMatrix = new THREE.Matrix3().getNormalMatrix(matrix);
  const samples: number[] = [];
  const times: number[] = [];
  for (let round = 0; round < 5; round++) {
    position.set(data);
    const start = Date.now();
    for (let i = 0; i < 4; i++) {
      if (normals) {
        position.applyNormalMatrix(normalMatrix);
      } else {
        position.applyMatrix4(matrix);
      }
    }
    times.push(Date.now() - start);
    for (let i = 0; i < position.array.length; i++) {
      samples.push(position.array[i]);
    }
  }
  return { samples, times };
}

const text = fs.readFileSync(new URL(import.meta.url), "utf8");
const body = text.slice(
  text.indexOf("function transform("),
  text.indexOf("const text")
);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-transform-"));
try {
  for (const normals of [false, true]) {
    const source = path.join(dir, "main.ts");
    fs.writeFileSync(
      source,
      `import {print} from 'ziran';\nimport * as THREE from '${process.cwd()}/modules/three/three.ts';\n${body}\nexport function main(){print(JSON.stringify(transform(${normals})));}`
    );
    const actual = JSON.parse(
      execFileSync("./ziran", ["run", source], {
        encoding: "utf8",
        maxBuffer: 4 * 1024 * 1024
      })
    );
    deepStrictEqual(actual.samples, transform(normals).samples);
    console.log(
      normals ? "normals" : "positions",
      actual.samples.length,
      "exact coordinates",
      actual.times,
      "ms"
    );
  }
} finally {
  fs.rmSync(dir, { recursive: true });
}
