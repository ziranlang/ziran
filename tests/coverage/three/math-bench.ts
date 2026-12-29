// Run with node --experimental-transform-types tests/coverage/three/math-bench.ts.
// Five local ZX rounds in ms, b382daa before and this revision after.
// Array bounds [153,141,141,143,163] to [7,6,6,6,5].
// Attribute bounds [182,180,179,171,166] to [14,9,12,10,10].
// Matrix products with output [88,88,86,83,83] to [44,42,43,43,44].
// Each scan round visits 6 x 8192 positions. Millisecond resolution and host
// load affect short rounds. Probe timings include construction and assertions
// inside the shared functions. Only kernels have fixed before/after workloads.
import * as THREE from "three";
import { execFileSync } from "node:child_process";
import { deepStrictEqual } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { maths } from "./maths.ts";
import { spatial } from "./spatial.ts";
import { curves } from "./curves.ts";

function kernels(kind: number) {
  const data: number[] = [];
  for (let i = 0; i < 8192; i++) {
    data.push((i % 137) - 60, ((i * 31) % 257) / 8, ((i * 47) % 201) - 71);
  }
  const attr = new THREE.Float32BufferAttribute(data, 3);
  const box = new THREE.Box3();
  const a = new THREE.Matrix4().makeScale(2, 3, -1),
    b = new THREE.Matrix4().makeTranslation(3, -2, 1),
    c = new THREE.Matrix4();
  const samples: number[] = [];
  const times: number[] = [];
  for (let round = 0; round < 5; round++) {
    const start = Date.now();
    if (kind === 2) {
      for (let i = 0; i < 8192; i++) {
        b.elements[12] = i - round;
        c.multiplyMatrices(a, b);
        c.toArray(samples, samples.length);
      }
    } else {
      for (let pass = 0; pass < 6; pass++) {
        const value = 200 + round * 6 + pass;
        data[pass * 3] = value;
        attr.setX(pass, value);
        if (kind === 0) {
          box.setFromArray(data);
        } else {
          box.setFromBufferAttribute(attr);
        }
        box.min.toArray(samples, samples.length);
        box.max.toArray(samples, samples.length);
      }
    }
    times.push(Date.now() - start);
  }
  return { samples, times };
}

const text = fs.readFileSync(new URL(import.meta.url), "utf8");
const body = text.slice(text.indexOf("function kernels("), text.indexOf("const text"));
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-math-"));

function run(code: string) {
  const src = path.join(dir, "main.ts");
  fs.writeFileSync(
    src,
    `import {print} from 'ziran';\nimport * as THREE from '${process.cwd()}/modules/three/three.ts';\n${code}`
  );
  return execFileSync("./ziran", ["run", src], {
    encoding: "utf8",
    maxBuffer: 16 * 1024 * 1024
  })
    .trim()
    .split("\n")
    .map((line) => JSON.parse(line));
}

try {
  for (const [kind, name] of [
    "Box3.setFromArray",
    "Box3.setFromBufferAttribute",
    "Matrix4.multiplyMatrices + toArray"
  ].entries()) {
    const [actual] = run(
      `${body}\nexport function main(){print(JSON.stringify(kernels(${kind})));}`
    );
    deepStrictEqual(actual.samples, kernels(kind).samples);
    console.log(name, actual.samples.length, "exact values", actual.times, "ms");
  }
  for (const [name, probe] of Object.entries({ maths, spatial, curves })) {
    const source = fs.readFileSync(new URL(name + ".ts", import.meta.url), "utf8");
    const rows = run(
      source.slice(source.indexOf("export function " + name + "(")) +
        `\nexport function main(){for(let i=0;i<5;i++){const start=Date.now();const values=${name}();const elapsed=Date.now()-start;print(JSON.stringify([elapsed,values]));}}`
    );
    const expected = probe();
    deepStrictEqual(rows.length, 5);
    for (const row of rows) {
      deepStrictEqual(row[1], expected);
    }
    console.log(
      name,
      Object.keys(expected).length,
      "observations",
      rows.map((row) => row[0]),
      "ms"
    );
  }
} finally {
  fs.rmSync(dir, { recursive: true });
}
