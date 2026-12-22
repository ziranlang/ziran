// Pictures the program loads itself, for view_pictures.mjs. The first row shows
// every format before it is ready, without a size of its own.
import { signal, type ImageHandle } from "ziran";
import { Canvas } from "ziran/three/fiber";
import {
  appendRecordImage,
  beginImage,
  cancelImage,
  finishImage,
  pollImage
} from "ziran/graphics/image";
import still from "../view-three/quarters.png";
import { files } from "./files";

function load(name: string): ImageHandle {
  const file = files.find((file) => file.name === name)!;
  const image = beginImage(file.mime, file.size, file.hash, "record");
  if (image === undefined) {
    throw new Error("no room for " + name);
  }
  for (let i = 0; i < file.bytes.length; i += 65536) {
    if (!appendRecordImage(image, file.bytes.slice(i, i + 65536))) {
      throw new Error("cannot load " + name);
    }
  }
  if (!finishImage(image)) {
    throw new Error("cannot finish " + name);
  }
  return image;
}

const names = ["png", "webp", "jpeg", "gif", "avif", "svg"];
const row = signal<ImageHandle[]>(names.map(load));
const single = signal<ImageHandle | undefined>(undefined);
const texture = signal(false);
const position: [number, number, number] = [0, 0, 5];

function report() {
  const states = row.value.map(pollImage);
  if (single.value) {
    states.push(pollImage(single.value));
  }
  console.log("states " + states.join(" "));
}

// The row and this picture fill all seven places, so the old one goes first.
function show(name: string) {
  if (single.value) {
    cancelImage(single.value);
  }
  single.value = load(name);
}

const steps: Record<string, () => void> = {
  r: report,
  // One handle in the row, below it and as a texture.
  s: () => {
    texture.value = true;
  },
  // Released while the view still shows it.
  c: () => row.value.forEach(cancelImage),
  e: () => {
    row.value = [];
  },
  d: () => show("damaged"),
  l: () => show("large"),
  p: () => show("png")
};

export default (
  <window title="Pictures" w={400} h={300} bg="#808080">
    <main
      style="margin:0;padding:0"
      autoFocus
      tabIndex={0}
      onKeyDown={(event) => steps[event.key]?.()}
    >
      <div style="display:flex;height:40px;align-items:flex-start">
        {row.value.map((image) => (
          <img src={image} />
        ))}
      </div>
      <div style="position:absolute;left:300px;top:0;width:100px">
        <img
          src={still}
          style="display:block;width:100px;height:40px;object-fit:contain"
        />
        <img
          src={still}
          style="display:block;width:100px;height:40px;object-fit:cover"
        />
        <img
          src={still}
          style="display:block;width:48px;height:40px"
          onFrame={() => ({ offsetX: 20, offsetY: 12 })}
        />
      </div>
      <div style="width:200px;height:160px">
        {single.value && <img src={single.value} style="width:100%" />}
      </div>
      {texture.value && (
        <div style="display:flex">
          <img src={row.value[0]} style="width:96px;height:80px" />
          <Canvas
            orthographic
            flat
            style="width:100px;height:100px"
            camera={{ position, zoom: 100 }}
          >
            <mesh>
              <planeGeometry args={[1, 1]} />
              <meshBasicMaterial map={row.value[0]} />
            </mesh>
          </Canvas>
        </div>
      )}
    </main>
  </window>
);
