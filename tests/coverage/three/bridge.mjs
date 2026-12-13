import { print } from "ziran";
import * as THREE from "./build/three.zx";

export function main() {
  const vertices = new THREE.Float32BufferAttribute([0, 0, 0, 1, 1, 0, -1, 1, 0], 3);
  vertices.setXYZ(1, 4, 2, 0);
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", vertices);
  geometry.setIndex([0, 1, 2]);
  geometry.scale(2, 2, 1);
  const material = new THREE.MeshBasicMaterial({
    color: "#3388ff",
    side: THREE.DoubleSide
  });
  const scene = new THREE.Scene();
  scene.add(new THREE.Mesh(geometry, material));
  const shape = scene.children[0].geometry;
  print(
    JSON.stringify([shape.getAttribute("position").getX(1), shape.getIndex().getX(2)])
  );
}
