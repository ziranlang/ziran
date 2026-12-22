import { bounds, print, viewport } from "ziran";
import { systemTheme } from "ziran/mui/system";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/platform.css";

const appearance = systemTheme();
const variants = ["plain", "text", "icon-button", "outlined", "tonal", "filled"];
const centered = "display:flex;align-items:center;justify-content:center";
let last = "";

/** One line per change: the window size and every button's box. */
function report(time: number): boolean {
  const changed = appearance.frame(time);
  let line = `view=${viewport().width}x${viewport().height}`;
  for (const variant of variants) {
    for (const id of [variant, `${variant}-pressed`]) {
      const box = bounds(id);
      if (box && box.width > 0) {
        line += ` ${id}=${box.x},${box.y},${box.width},${box.height}`;
      }
    }
  }
  if (line !== last) {
    last = line;
    print(line);
  }
  return changed;
}

function Mark() {
  return (
    <svg width="20" height="20" viewBox="0 0 20 20" aria-hidden="true">
      <path d="M2 2h16v16h-16z" fill="currentColor" />
    </svg>
  );
}

export default (
  <window title="Pressed buttons" w={400} h={500}>
    <main
      className={appearance.className()}
      style={appearance.style() + ";padding:16px;min-height:500px"}
      onFrame={report}
    >
      {variants.map((variant) => (
        <div key={variant} style="display:flex;gap:16px;margin-bottom:12px">
          <button
            id={variant}
            className={`mui-${variant}`}
            style={centered}
            aria-label={variant}
          >
            <Mark />
          </button>
          <button
            id={`${variant}-pressed`}
            className={`mui-${variant}`}
            style={centered}
            aria-label={`${variant} pressed`}
            aria-pressed={true}
          >
            <Mark />
          </button>
        </div>
      ))}
    </main>
  </window>
);
