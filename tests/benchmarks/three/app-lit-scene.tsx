import { useState } from "react";
import { Canvas, useFrame } from "@react-three/fiber";
import { DoubleSide } from "three";

// The runner and the manifest expect this exact stop frame.
const FREEZE = 90;

// One flat ground quad built from typed arrays, as react-three-fiber requires
// for bufferAttribute: a Float32Array per attribute and a Uint16Array index.
const quadPositions = new Float32Array([
  -1.5, 0, -1, 1.5, 0, -1, 1.5, 0, 1, -1.5, 0, 1
]);
const quadNormals = new Float32Array([0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0]);
const quadIndices = new Uint16Array([0, 1, 2, 0, 2, 3]);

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
        camera={{ position: [0, 0.8, 5], fov: 45 }}
        style={{ width: 640, height: 360, display: "block" }}
      >
        <Driver tick={() => setFrame((f: number) => Math.min(f + 1, FREEZE))} />
        <color attach="background" args={["#20232a"]} />
        <ambientLight intensity={0.5} />
        <directionalLight position={[3, 4, 5]} intensity={2.4} />
        <mesh position={[-1.8, 0, 0]} onClick={() => setClicks((c: number) => c + 1)}>
          <sphereGeometry args={[0.9, 48, 24]} />
          <meshStandardMaterial color="#4f9dff" metalness={0.2} roughness={0.3} />
        </mesh>
        <mesh
          position={[1.6, 0, 0]}
          rotation={[0.5, move * 0.01, 0]}
          onClick={() => setClicks((c: number) => c + 1)}
        >
          <cylinderGeometry args={[0.55, 0.55, 1.6, 48]} />
          <meshStandardMaterial color="orange" roughness={0.35} />
        </mesh>
        <mesh position={[1.9, 1.3, -0.6]} rotation={[0, -0.4, move * 0.006]}>
          <planeGeometry args={[1.4, 1.4]} />
          <meshBasicMaterial color="#ffd166" side={DoubleSide} />
        </mesh>
        <mesh position={[0, -1.4, 0]} rotation={[-Math.PI / 2, 0, 0]}>
          <bufferGeometry>
            <bufferAttribute attach="attributes-position" args={[quadPositions, 3]} />
            <bufferAttribute attach="attributes-normal" args={[quadNormals, 3]} />
            <bufferAttribute attach="index" args={[quadIndices, 1]} />
          </bufferGeometry>
          <meshLambertMaterial color="#3a7d44" side={DoubleSide} />
        </mesh>
      </Canvas>
      <p id="clicks">{`clicks ${clicks}`}</p>
      <p id="frame">{`frame ${move}`}</p>
    </main>
  );
}
