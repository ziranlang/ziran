import { native, signal } from "ziran";
import { Canvas } from "ziran/three/fiber";

const collect = native("test.collect") as (value: any) => any;
const time = signal<number>(0);
const label = signal<number>(0);

function frame(now: number): any {
  time.value = now;
  if (now === 1000) {
    label.value++;
    return true;
  }
  if (now === 1400) {
    return false;
  }
  return { scene: true };
}

export default (
  <window title="Retained Three regression" w={300} h={280}>
    <main onFrame={() => false}>
      <Canvas
        id="scene"
        orthographic
        flat
        style={() =>
          time.value >= 1100 ? "width:220px;height:200px" : "width:200px;height:200px"
        }
        camera={() => collect({ position: [0, 0, 5], zoom: 50 })}
        onFrame={frame}
      >
        <group suspendWhenHidden visible={time.value !== 300 && time.value !== 400}>
          <group position={[time.value === 500 ? 1.5 : 0, 0, 0]}>
            <mesh
              id="cube"
              aria-label={time.value >= 1300 ? "Moved cube" : "Cube"}
              rotation={[0, time.value < 200 ? time.value / 500 : 0, 0]}
              onClick={() => {
                label.value++;
              }}
            >
              <boxGeometry args={[1, 1, 1]} />
              <meshBasicMaterial
                color={collect(time.value < 200 ? "orange" : "blue")}
              />
            </mesh>
          </group>
        </group>
        {time.value >= 1200 ? <ambientLight intensity={1} /> : null}
      </Canvas>
      <p id="label">Count {label.value}</p>
    </main>
  </window>
);
