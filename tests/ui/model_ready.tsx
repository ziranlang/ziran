import { print, signal, type Element } from "ziran";
import { Canvas, SkinnedModel, modelReady } from "ziran/three/fiber";
import triangle from "./model_ready.bin";

// A model is read beside the program, and two models of one file share it. The image
// inside the file has to be the program's own bytes afterwards, or drawing fails.
const shown = signal<Element | undefined>(undefined);
let phase = 0;
let asked = 0;

function wrong(what: string): void {
  let refused = "";
  try {
    modelReady(what as never);
  } catch (error) {
    refused = String(error);
  }
  if (!refused.includes("model bytes must be a resource")) {
    throw "Text was taken as a resource: " + refused;
  }
}

function frame(): boolean {
  if (phase === 0) {
    wrong("text");
    // A page in a browser has no thread for it and says yes at once.
    if (!modelReady(triangle)) {
      print("read beside the program");
    }
    phase = 1;
  } else if (phase === 1) {
    asked++;
    if (!modelReady(triangle)) {
      if (asked > 1000) {
        throw "The model never became ready";
      }
      return true;
    }
    phase = 2;
    shown.value = (
      <Canvas>
        <ambientLight />
        <SkinnedModel bytes={triangle} />
        <SkinnedModel bytes={triangle} position={[1, 0, 0]} />
      </Canvas>
    );
  } else if (phase < 12) {
    phase++;
  } else if (phase === 12) {
    if (!modelReady(triangle)) {
      throw "A model in use has to be ready";
    }
    phase = 13;
    print("PASS model ready");
  }
  return true;
}

export default (
  <window title="Model ready" w={300} h={200}>
    <div style="width:300px;height:200px" onFrame={frame}>
      {() => shown.value}
    </div>
  </window>
);
