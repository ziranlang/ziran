import { useState } from "react";
import { Canvas, useFrame } from "@react-three/fiber";

// The runner and the manifest expect this exact stop frame.
const FREEZE = 90;
const STEP = 0.02;

// useFrame runs once per rendered frame on both runtimes. The counter stops
// at FREEZE, so the frozen pose is a pure function of the frame number.
function Driver({ tick }: { tick: () => void }) {
  useFrame(() => tick());
  return null;
}

export function App() {
  const [frame, setFrame] = useState(0);
  const [clicks, setClicks] = useState(0);
  const move = Math.min(frame, FREEZE);
  return (
    <main>
      <Canvas
        camera={{ position: [0, 0.6, 4], fov: 50 }}
        style={{ width: 640, height: 360, display: "block" }}
      >
        <Driver tick={() => setFrame((f: number) => Math.min(f + 1, FREEZE))} />
        <color attach="background" args={["#20232a"]} />
        <ambientLight intensity={0.6} />
        <directionalLight position={[2, 3, 4]} intensity={2.2} />
        <mesh
          rotation={[0, move * STEP, 0]}
          onClick={() => setClicks((c: number) => c + 1)}
        >
          <boxGeometry args={[1.4, 1.4, 1.4]} />
          <meshStandardMaterial
            color={clicks % 2 ? "gold" : "orange"}
            roughness={0.4}
          />
        </mesh>
        <mesh position={[0, -1.3, 0]} rotation={[-Math.PI / 2, 0, 0]}>
          <circleGeometry args={[3, 64]} />
          <meshLambertMaterial color="#3a7d44" />
        </mesh>
      </Canvas>
      <p id="clicks">{`clicks ${clicks}`}</p>
      <p id="frame">{`frame ${move}`}</p>
    </main>
  );
}
