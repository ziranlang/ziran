import * as THREE from "three";
import { deepStrictEqual } from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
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
  // Replace samplers after construction. Mesh creation must use the current
  // callbacks and leave the ordinary public samples as independent vectors.
  const custom = perforatedShapes();
  const island = custom[1];
  const sampled = island.extractPoints(12);
  const replacement = new THREE.Shape();
  replacement.extractPoints = () => sampled;
  const overridden = capSummary(
    new THREE.ShapeGeometry([custom[0], replacement]),
    0,
    0
  );
  const hole = island.holes[0];
  const holePoints = hole.getPoints(12);
  hole.getPoints = () => holePoints;
  hole.curves.length = 0;
  const edge = island.curves[0];
  const ends = edge.getPoints(1);
  edge.getPoints = () => ends;
  (edge as any).v1.x = 100;
  const modified = capSummary(new THREE.ShapeGeometry(custom), 0, 0);
  return { times, checks, overridden, modified };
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
export function main(){
  const result = trace();
  const shapes = perforatedShapes();
  const buffers: any[] = [];
  for (const g of [new THREE.ShapeGeometry(shapes),
    new THREE.ExtrudeGeometry(shapes, {depth:4, bevelEnabled:false}),
    new THREE.ExtrudeGeometry(shapes, {depth:4, bevelSegments:2})]) {
    for (let i = 0; i < 4; i++) buffers.push((g as any).children[i].props.array);
  }
  print(JSON.stringify([result, buffers]));
}`
  );
  const [result, buffers] = JSON.parse(
    execFileSync("./ziran", ["run", source], { encoding: "utf8" })
  );
  // Before the mesh optimization, Three module 715cd75 produced these
  // positions, normals, UVs and indices for all three variants.
  deepStrictEqual(
    createHash("sha256").update(JSON.stringify(buffers)).digest("hex"),
    "0b26a76ca45a354170ab2968775665205291fe6c931936d6e044be4aba659172"
  );
  deepStrictEqual(result.overridden, reference.checks[0]);
  deepStrictEqual(result.modified, reference.checks[0]);
  deepStrictEqual(reference.modified, reference.checks[0]);
  deepStrictEqual(reference.overridden, reference.checks[0]);
  deepStrictEqual(result.checks, reference.checks);
  console.log(result.checks.length, "matching meshes, ms per 16 pairs", result.times);
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}
