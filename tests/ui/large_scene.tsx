import { print } from "ziran";

let frames = 0;
const rows: any[] = [];
for (let y = 0; y < 120; y++) {
  const runs: any[] = [];
  for (let x = 0; x < 480; x++) {
    runs.push(
      <span
        style={
          x % 2
            ? "color:#ff0000;background:#0000ff"
            : "color:#00ff00;background:#ffff00"
        }
      >
        X
      </span>
    );
  }
  const row: any = (
    <div style="height:2px;line-height:2px;font-size:2px;white-space:pre">{runs}</div>
  );
  row.nativeMemo = runs;
  rows.push(row);
}

function frame(): boolean {
  frames++;
  if (frames === 4) {
    print("large-scene: 57600 styled cells, retained rebuilds complete");
  }
  return frames < 4;
}

export default (
  <window title="Large scene regression" w={1200} h={400}>
    <main onFrame={frame}>{rows}</main>
  </window>
);
