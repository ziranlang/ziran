// 3D textures in the formats browsers decode, for view_three.mjs.
import { signal } from "ziran";
import { Canvas } from "ziran/three/fiber";
import png from "./quarters.png";
import webp from "./quarters.webp";
import avif from "./quarters.avif";
import red from "./red.webp";
import blue from "./blue.webp";
import damaged from "./damaged.webp";

const pictures = [png, webp, avif];
const color = signal("red");
const broken = signal(false);
const moves = signal(0);
const label = signal("none");
const position: [number, number, number] = [0, 0, 5];

export default (
  <window title="Textures" w={500} h={300} bg="#808080">
    <main style="margin:0;padding:0">
      <Canvas
        id="formats"
        orthographic
        flat
        frameloop="demand"
        style="width:500px;height:100px"
        camera={{ position, zoom: 100 }}
      >
        {pictures.map((map, i) => (
          <mesh position={[i - 2, 0, 0]}>
            <planeGeometry args={[0.8, 0.8]} />
            <meshBasicMaterial map={map} transparent />
          </mesh>
        ))}
        <mesh position={[2, 0, 0]} visible={broken.value}>
          <planeGeometry args={[0.8, 0.8]} />
          <meshBasicMaterial map={damaged} color="#ffff00" />
        </mesh>
      </Canvas>
      <Canvas
        id="changing"
        orthographic
        flat
        frameloop="demand"
        style="width:500px;height:100px"
        camera={{ position, zoom: 100 }}
      >
        <mesh
          position={[moves.value % 2 ? 1 : -1, moves.value / 10000, 0]}
          onClick={() => {
            label.value = "picture " + color.value;
          }}
        >
          <planeGeometry args={[0.8, 0.8]} />
          <meshBasicMaterial map={color.value === "red" ? red : blue} />
        </mesh>
      </Canvas>
      <button
        id="swap"
        onClick={() => (color.value = color.value === "red" ? "blue" : "red")}
      >
        Swap
      </button>
      <button id="move" onClick={() => moves.value++}>
        Move
      </button>
      <button id="break" onClick={() => (broken.value = true)}>
        Break
      </button>
      <p id="label">Last {label.value}</p>
    </main>
  </window>
);
