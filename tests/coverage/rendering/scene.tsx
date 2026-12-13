import * as THREE from "../../../modules/three/three";
import { Canvas } from "../../../modules/three/fiber";

const scene = new THREE.Scene();
const box = new THREE.Mesh(
  new THREE.BoxGeometry(2, 2, 2),
  new THREE.MeshBasicMaterial({ color: "#ff0000" })
);
box.position.x = 1;
const plane = new THREE.Mesh(
  new THREE.PlaneGeometry(6, 4),
  new THREE.MeshBasicMaterial({ color: "#00ff00" })
);
// Submit the obscured plane last to distinguish depth testing from paint order.
scene.add(box, plane);

export default (
  <window title="Native Three scene" w={360} h={240} bg="#ffffff">
    <Canvas
      style="height: 240px; display: block; width: 100%"
      camera={{ position: [0, 0, 4], fov: 90 }}
      flat={true}
    >
      <color attach="background" args={["#0000ff"]} />
      {scene}
    </Canvas>
  </window>
);
