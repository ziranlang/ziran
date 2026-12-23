import { bounds, print, signal } from "ziran";
import { fromSystemTheme } from "ziran/mui/system";
import { readSystemTheme } from "ziran/theme/system";
import "ziran/mui/styles";

// A dark app on a light desktop or a light one on a dark desktop, as after a choice in
// its settings: the desktop's fonts and measures with colors of its own.
const system = readSystemTheme();
if (system.state !== "ready") {
  throw Error("no system theme");
}
const night = system.theme.mode === "light";
const back = night ? "#141218" : "#fdf8ff";
const text = night ? "#f3f1f5" : "#1c1b20";
const theme = fromSystemTheme({
  ...system.theme,
  mode: night ? "dark" : "light",
  colors: {
    ...system.theme.colors,
    window: back,
    surface: back,
    surfaceContainer: back,
    surfaceRaised: back,
    surfaceText: text,
    field: back,
    fieldText: text,
    text
  }
})!;
const names = ["plain", "parts", "flat", "field", "select"];
const frames = signal(0);

function frame(): boolean {
  if (++frames.value === 8) {
    for (const id of names) {
      const box = bounds(id)!;
      print(`sample ${id}=${box.x},${box.y},${box.width},${box.height}`);
    }
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="App scheme" w={320} h={300}>
    <main className={theme.className} style={theme.style} onFrame={frame}>
      <p>
        <button id="plain">Plain button</button>
      </p>
      <p>
        <button id="parts">
          <span>Button of parts</span>
        </button>
      </p>
      <p>
        <button id="flat" className="mui-text">
          <span>Flat button</span>
        </button>
      </p>
      <p>
        <input id="field" value="Some text" />
      </p>
      <p>
        <select id="select">
          <option>An option</option>
        </select>
      </p>
    </main>
  </window>
);
