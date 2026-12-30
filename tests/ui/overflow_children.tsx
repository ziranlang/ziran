import { bounds, print, signal } from "ziran";

// More elements than a view can hold: the first ones show, the rest are left out.
const COUNT = 70000;
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 4) {
    for (const id of ["alive", "mixed", "d0", "d60000", "d69999"]) {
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
  children.push(<div id={`d${i}`} style="width:1px;height:1px;flex-shrink:0" />);
}

export default (
  <window title="Too many children" w={800} h={400}>
    <p id="alive" onFrame={frame}>
      still running
    </p>
    <div style="display:flex">
      left<span id="mixed">middle</span>right
    </div>
    <div style="display:flex;flex-wrap:wrap;width:800px">{children}</div>
  </window>
);
