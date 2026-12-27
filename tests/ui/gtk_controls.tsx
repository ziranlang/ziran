import { bounds, print, signal } from "ziran";
import { systemTheme } from "ziran/mui/system";
import { Slider } from "ziran/mui/slider";
import { Switch } from "ziran/mui/switch";
import "ziran/mui/styles";

const appearance = systemTheme();
const on = signal(true);
const level = signal("40");
const frames = signal(0);

function frame(time: number): boolean {
  const changed = appearance.frame(time);
  if (++frames.value === 8) {
    for (const id of ["switch", "slider", "progress", "meter", "field", "error"]) {
      const box = bounds(id)!;
      print(`sample ${id}=${box.x},${box.y},${box.width},${box.height}`);
    }
    print("ready");
  }
  return changed || frames.value < 10;
}

export default (
  <window title="GTK controls" w={320} h={300}>
    <main className={appearance.className()} style={appearance.style()} onFrame={frame}>
      <Switch
        id="switch"
        label={() => "Sync"}
        checked={() => on.value}
        onChange={(value: boolean) => {
          on.value = value;
        }}
      />
      <Slider
        id="slider"
        label={() => "Volume"}
        value={() => level.value}
        min={0}
        max={100}
        onChange={(value: string) => {
          level.value = value;
        }}
      />
      <p>
        <progress id="progress" value={40} max={100} style="width:200px" />
        <meter id="meter" value={40} max={100} style="width:64px" />
      </p>
      <p>
        <input id="field" placeholder="MMMMMMMM" />
      </p>
      <p>
        <button id="error" className="mui-filled mui-error">
          Delete
        </button>
      </p>
    </main>
  </window>
);
