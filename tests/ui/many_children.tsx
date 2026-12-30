import { bounds, print, signal } from "ziran";
import icon from "./bindings_frame_image.png";

// 5,000 children of one element: buttons, boxes and pictures in turn, 100 to a row.
const COUNT = 5000;
const frames = signal(0);
const cell =
  "width:8px;height:8px;margin:0;padding:0;border:0;min-width:0;flex-shrink:0";
const names = ["b0", "c1", "i2", "b2499", "i4997", "b4998", "c4999"];

function frame(): boolean {
  frames.value++;
  if (frames.value === 4) {
    for (const id of names) {
      const box = bounds(id);
      print(
        box
          ? `sample ${id}=${box.x},${box.y},${box.width},${box.height}`
          : `missing ${id}`
      );
    }
    print("ready");
  }
  return frames.value < 6;
}

const children: any[] = [];
for (let i = 0; i < COUNT; i++) {
  if (i % 3 === 0) {
    children.push(
      <button
        id={`b${i}`}
        style={cell + ";background:#2060c0"}
        onClick={() => print(`clicked ${i}`)}
      />
    );
  } else if (i % 3 === 1) {
    children.push(<div id={`c${i}`} style={cell + ";background:#c04020"} />);
  } else {
    children.push(<img id={`i${i}`} src={icon} style={cell} />);
  }
}

export default (
  <window title="Many children" w={800} h={400}>
    <main
      onFrame={frame}
      style="display:flex;flex-wrap:wrap;width:800px;margin:0;padding:0;gap:0"
    >
      {children}
    </main>
  </window>
);
