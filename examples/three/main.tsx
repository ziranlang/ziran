import { signal } from "ziran";
import { Canvas, DoubleSide } from "../../modules/three/fiber";
import icon from "../counter/icon.png";

const time = signal<number>(0);
const hovered = signal<boolean>(false);
const clicks = signal<number>(0);

function advance(now: number) {
  time.value = now / 1000;
}

function Scene() {
  return (
    <Canvas
      style="height: 360px"
      camera={{ position: [0, 1.5, 6], fov: 50 }}
      onFrame={advance}
    >
      <color attach="background" args={["#20232a"]} />
      <ambientLight intensity={0.4} />
      <directionalLight position={[3, 4, 5]} intensity={2.5} />
      <pointLight position={[-3, 2, 2]} intensity={8} color="#ff9966" />
      <mesh
        position={[-1.6, 0, 0]}
        rotation={[time.value * 0.6, time.value, 0]}
        onClick={() => {
          clicks.value = clicks.value + 1;
        }}
        onPointerEnter={() => {
          hovered.value = true;
        }}
        onPointerLeave={() => {
          hovered.value = false;
        }}
      >
        <boxGeometry args={[1.2, 1.2, 1.2]} />
        <meshStandardMaterial
          color={hovered.value ? "hotpink" : clicks.value % 2 ? "gold" : "orange"}
          roughness={0.4}
        />
      </mesh>
      <mesh position={[0.4, 0, 0]}>
        <sphereGeometry args={[0.8, 48, 24]} />
        <meshStandardMaterial color="#4f9dff" metalness={0.3} roughness={0.25} />
      </mesh>
      <mesh position={[2.3, 0, 0]} rotation={[0, -0.4, 0]}>
        <planeGeometry args={[1.4, 1.4]} />
        <meshBasicMaterial map={icon} side={DoubleSide} transparent={true} />
      </mesh>
      <mesh position={[0, -1.2, 0]} rotation={[-Math.PI / 2, 0, 0]}>
        <circleGeometry args={[4, 64]} />
        <meshLambertMaterial color="#3a7d44" />
      </mesh>
    </Canvas>
  );
}

export function Screen() {
  return (
    <main color="#fff">
      <Scene />
      <p>clicks: {clicks.value}</p>
    </main>
  );
}

export default (
  <window title="Three" w={720} h={420} bg="#101010">
    <Screen />
  </window>
);
