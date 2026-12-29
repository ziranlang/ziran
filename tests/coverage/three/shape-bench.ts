import * as THREE from "three";
import { deepStrictEqual } from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { perforatedShapes, capSummary } from "./solids.ts";

function trace() {
  const shapes = perforatedShapes();
  const options = { depth: 4, bevelEnabled: false };
  const times: number[] = [];
  const checks: any[] = [];
  for (let round = 0; round < 5; round++) {
    const meshes: any[] = [];
    const start = Date.now();
    for (let i = 0; i < 16; i++) {
      meshes.push(new THREE.ShapeGeometry(shapes));
      meshes.push(new THREE.ExtrudeGeometry(shapes, options));
    }
    times.push(Date.now() - start);
    for (let i = 0; i < meshes.length; i++) {
      checks.push(capSummary(meshes[i], 0, i % 2 ? 4 : 0));
    }
  }
  return { times, checks };
}

const reference = trace();
// Areas 96-4-12-4 and 64-16. Boundary length 44+14+8+32+16.
deepStrictEqual(reference.checks[0], [[152, 96, 0, 0], 0, 0, 0, 0]);
deepStrictEqual(reference.checks[1], [[152, 96, -152, -96], 0, 0, 912, 2976]);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-shape-"));
try {
  const source = path.join(dir, "mesh.ts");
  const probes = fs.readFileSync(new URL("./solids.ts", import.meta.url), "utf8");
  fs.writeFileSync(
    source,
    `import {print} from 'ziran';
import * as THREE from '${process.cwd()}/modules/three/three.ts';
${probes.slice(probes.indexOf("export function perforatedShapes("))}
${trace.toString()}
export function main(){print(JSON.stringify(trace()));}`
  );
  const result = JSON.parse(
    execFileSync("./ziran", ["run", source], { encoding: "utf8" })
  );
  deepStrictEqual(result.checks, reference.checks);
  console.log(result.checks.length, "matching meshes, ms per 16 pairs", result.times);
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}
