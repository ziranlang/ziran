import * as THREE from "../../modules/three/three";
import { Canvas } from "../../modules/three/fiber";

const scene = new THREE.Scene();
const stack = new THREE.Group();
const light = new THREE.DirectionalLight("#fff6e6", 3);
light.position.set(3, 5, 4);
scene.add(stack, light, new THREE.AmbientLight("#ffffff", 0.8));

const colors = ["#167eaa", "#1fbaad", "#ffae45", "#ff624d"];
for (let i = 0; i < colors.length; i++) {
  const tile = new THREE.Mesh(
    new THREE.BoxGeometry(1.8, 0.32, 1.8),
    new THREE.MeshStandardMaterial({ color: colors[i] })
  );
  tile.position.y = (i - 1.5) * 0.48;
  tile.rotation.y = i * 0.36;
  stack.add(tile);
}

let spinning = true;
let last = 0;

function frame(now: number) {
  if (spinning && last) {
    stack.rotation.y += (now - last) / 1000;
  }
  last = now;
}

export default (
  <window title="Twisted stack" w={720} h={320}>
    <Canvas
      style="height:320px;display:block"
      camera={{ position: [0, 2.4, 4.5], fov: 40 }}
      onClick={() => {
        spinning = !spinning;
      }}
      onFrame={frame}
    >
      {scene}
    </Canvas>
  </window>
);
