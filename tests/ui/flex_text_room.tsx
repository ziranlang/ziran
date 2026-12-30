import { bounds, print, signal } from "ziran";

// Each piece of text between flex items takes an element of its own while it is laid
// out. 40 pieces need more than the room that the 50 elements asked for.
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 4) {
    for (const id of ["s0", "s39"]) {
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
for (let i = 0; i < 40; i++) {
  children.push(
    `text ${i}`,
    <span id={`s${i}`} style="width:8px;height:8px;flex-shrink:0" />
  );
}

export default (
  <window title="Text between flex items" w={800} h={400}>
    <main onFrame={frame} style="display:flex;flex-wrap:wrap;width:800px;margin:0">
      {children}
    </main>
  </window>
);
