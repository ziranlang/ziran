import { bounds, print, signal } from "ziran";

// A kept region that a full view cuts short is whole again once there is room.
const frames = signal(0);
const full = signal(true);
const cell = "width:1px;height:1px;flex-shrink:0";

function frame(): boolean {
  frames.value++;
  if (frames.value === 4 || frames.value === 8) {
    for (const id of ["r0", "r199"]) {
      const box = bounds(id);
      print(
        box
          ? `sample ${id}-${frames.value}=${box.x},${box.y},${box.width},${box.height}`
          : `missing ${id}-${frames.value}`
      );
    }
    if (full.value) {
      full.value = false;
    } else {
      print("ready");
    }
  }
  return frames.value < 10;
}

const fillers: any[] = [];
for (let i = 0; i < 65430; i++) {
  fillers.push(<div style={cell} />);
}

const rows: any[] = [];
for (let i = 0; i < 200; i++) {
  rows.push(<div id={`r${i}`} style={cell} />);
}

const region: any = <div style="display:flex">{rows}</div>;
region.nativeMemo = [];

export default (
  <window title="Region in a full view" w={800} h={400}>
    <p onFrame={frame}>running</p>
    <main style="margin:0">
      <div when={full.value} style="display:flex;flex-wrap:wrap;width:800px">
        {fillers}
      </div>
      {region}
    </main>
  </window>
);
