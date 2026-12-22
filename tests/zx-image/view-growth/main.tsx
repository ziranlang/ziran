// Takes 24 MiB more with every input event and picture, for view_growth.mjs.
// Its elements are directly in the window.
import { signal } from "ziran";
import { Canvas } from "ziran/three/fiber";
import red from "./red.webp";
import blue from "./blue.webp";

const kept: Uint8Array[] = [];
const text = signal("");
const map = signal(red);
const position: [number, number, number] = [0, 0, 5];

function grow() {
  const bytes = new Uint8Array(24 << 20);
  bytes.fill(kept.length + 1);
  kept.push(bytes);
}

export default (
  <window title="Growth" w={400} h={300} bg="#808080">
    <Canvas
      id="scene"
      orthographic
      flat
      style="width:400px;height:100px"
      camera={{ position, zoom: 100 }}
    >
      <mesh>
        <planeGeometry args={[0.8, 0.8]} />
        <meshBasicMaterial map={map.value} />
      </mesh>
    </Canvas>
    <input
      id="field"
      value={text.value}
      onInput={(value) => {
        grow();
        text.value = value;
      }}
    />
    <button
      id="swap"
      onClick={() => {
        map.value = blue;
        grow();
      }}
    >
      Swap
    </button>
    <p id="label">
      {text.value} {kept.reduce((sum, bytes) => sum + bytes[bytes.length - 1], 0)}
    </p>
  </window>
);
