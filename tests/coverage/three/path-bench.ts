// Run from the repository root with node tests/coverage/three/path-bench.ts.
import * as THREE from "three";
import { execFileSync } from "node:child_process";
import { deepStrictEqual } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";

function trace() {
  const route = new THREE.CurvePath<THREE.Vector2>();
  for (let i = 0; i < 256; i++) {
    const line = new THREE.LineCurve(
      new THREE.Vector2(Math.ceil(i / 2), Math.floor(i / 2)),
      new THREE.Vector2(Math.ceil((i + 1) / 2), Math.floor((i + 1) / 2))
    );
    line.arcLengthDivisions = 8;
    route.add(line);
  }
  const target = new THREE.Vector2();
  route.getLength();
  const samples: number[] = [];
  const times: number[] = [];
  for (let round = 0; round < 5; round++) {
    const start = Date.now();
    for (let i = 0; i < 1024; i++) {
      const p = route.getPoint(((i * 37) % 1024) / 1024, target);
      samples.push(p.x);
      samples.push(p.y);
    }
    times.push(Date.now() - start);
  }
  return { samples, times };
}

const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-path-"));
try {
  const source = path.join(dir, "main.ts");
  fs.writeFileSync(
    source,
    `import {print} from 'ziran';\nimport * as THREE from '${process.cwd()}/modules/three/three.ts';\n${trace.toString()}\nexport function main(){print(JSON.stringify(trace()));}`
  );
  const actual = JSON.parse(
    execFileSync("./ziran", ["run", source], { encoding: "utf8" })
  );
  deepStrictEqual(actual.samples, trace().samples);
  console.log(actual.samples.length, "exact coordinates", actual.times, "ms");
} finally {
  fs.rmSync(dir, { recursive: true });
}
