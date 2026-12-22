import { bounds, print, signal } from "ziran";
import { systemTheme } from "ziran/mui/system";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/platform.css";

const appearance = systemTheme();
const own = systemTheme({ palette: { primary: "#6a1b9a" } });
const tones = ["primary", "secondary", "error", "warning", "info", "success"];
const frames = signal(0);

function frame(time: number): boolean {
  const changed = appearance.frame(time) || own.frame(time);
  if (++frames.value === 8) {
    for (const id of [...tones, "disabled", "inline", "own"]) {
      const box = bounds(id)!;
      print(`sample ${id}=${box.x},${box.y},${box.width},${box.height}`);
    }
    print("ready");
  }
  return changed || frames.value < 10;
}

export default (
  <window title="Button tones" w={300} h={520}>
    <main className={appearance.className()} style={appearance.style()} onFrame={frame}>
      {tones.map((tone) => (
        <p>
          <button id={tone} className={`mui-filled mui-${tone}`}>
            {tone}
          </button>
        </p>
      ))}
      <p>
        <button id="disabled" className="mui-filled mui-error" disabled={true}>
          disabled
        </button>
      </p>
      <p>
        <button
          id="inline"
          className="mui-filled"
          style="--mui-tone:#123456;--mui-on-tone:#ffffff"
        >
          inline
        </button>
      </p>
      <div className={own.className()} style={own.style()}>
        <button id="own" className="mui-filled mui-primary">
          own
        </button>
      </div>
    </main>
  </window>
);
