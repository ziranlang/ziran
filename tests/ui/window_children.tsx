import { bounds, print, signal } from "ziran";
import { Switch } from "ziran/mui/switch";
import "ziran/mui/foundation.css";
import "ziran/mui/controls.css";

const names = ["button", "check", "switch", "label", "bold"];
const on = signal(false);
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    for (const id of names) {
      const box = bounds(id)!;
      print(`sample ${id}=${box.x},${box.y},${box.width},${box.height}`);
    }
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Window children" windowClass="window-children" w={420} h={460}>
    <div onFrame={frame} />
    <button id="button">Save</button>
    <input id="check" type="checkbox" />
    <Switch
      id="switch"
      label={() => "Sync"}
      checked={() => on.value}
      onChange={(value: boolean) => {
        on.value = value;
      }}
    />
    <label id="label">Name of the board</label>
    <strong id="bold">
      Bold <em>and slanted</em> text
    </strong>
  </window>
);
