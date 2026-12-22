import { bounds, print, signal } from "ziran";
import { contrastRatio } from "ziran/mui/colors";
import { fromSystemTheme, systemTheme } from "ziran/mui/system";
import { parseSystemTheme, readSystemTheme } from "ziran/theme/system";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/material.css";
import "ziran/mui/navigation.css";
import "ziran/mui/platform.css";
import "./accent_ink.css";

const appearance = systemTheme();
const samples = ["text", "outlined", "link", "on-surface", "step", "selected"];
const frames = signal(0);

function expect(condition: boolean, message: string): void {
  if (!condition) {
    throw new Error(message);
  }
}

/** The real theme's ink reads everywhere, and invented palettes are corrected. */
function check(): void {
  const live = readSystemTheme();
  if (live.state !== "ready") {
    throw new Error("no system theme");
  }
  const theme = live.theme;
  const least = (ink: string, colors: typeof theme.colors) =>
    Math.min(
      contrastRatio(ink, colors.window),
      contrastRatio(ink, colors.surface),
      contrastRatio(ink, colors.surfaceContainer),
      contrastRatio(ink, colors.surfaceRaised),
      contrastRatio(ink, colors.field)
    );
  const ink = theme.colors.accentInk!;
  const ratio = least(ink, theme.colors);
  print(
    `theme ${theme.name} ${theme.mode} contrast=${theme.highContrast} accent=${theme.colors.accent} ` +
      `ink=${ink} ratio=${ratio.toFixed(2)}`
  );
  expect(ratio >= 4.5, "the accent ink must read on every background");

  const parse = (colors: Record<string, string>) => {
    const reply = JSON.stringify({
      state: "ready",
      theme: { ...theme, colors: { ...theme.colors, ...colors } }
    });
    const parsed = parseSystemTheme(reply);
    if (parsed.state !== "ready") {
      throw new Error("palette refused");
    }
    return parsed.theme.colors;
  };
  const flat = (background: string) => ({
    window: background,
    surface: background,
    surfaceContainer: background,
    surfaceRaised: background,
    field: background
  });
  const kept = parse({ ...flat("#ffffff"), accentInk: "#1b6acb" });
  expect(kept.accentInk === "#1b6acb", "a readable color stays as it is");
  const dim = parse({ ...flat("#333333"), accentInk: "#15539e" });
  expect(least(dim.accentInk!, dim) >= 4.5, "a dim color is lightened");
  const [r, g, b] = [1, 3, 5].map((at) =>
    parseInt(dim.accentInk!.slice(at, at + 2), 16)
  );
  const hue = 240 - (60 * (g - r)) / (b - r);
  const was = 240 - (60 * (0x53 - 0x15)) / (0x9e - 0x15);
  expect(
    b > g && g > r && Math.abs(hue - was) < 2,
    `the hue is kept: ${dim.accentInk}`
  );
  const pale = parse({ ...flat("#ffffff"), accentInk: "#ffee00" });
  expect(least(pale.accentInk!, pale) >= 4.5, "a pale color is darkened");
  const mixed = parse({
    ...flat("#ffffff"),
    window: "#000000",
    surface: "#808080",
    accentInk: "#ff0000"
  });
  expect(mixed.accentInk === mixed.text, "an impossible palette uses its text color");

  const { accentInk, ...rest } = theme.colors;
  expect(accentInk === ink, "the ink is stable");
  const plain = fromSystemTheme({ ...theme, colors: rest });
  expect(
    plain!.style.includes(`--mui-primary-ink:${rest.accent}`),
    "a theme without an ink uses its accent"
  );
  const own = fromSystemTheme(theme, { palette: { primary: "#006c4c" } });
  expect(!own!.style.includes("--mui-primary-ink"), "an app's own accent is untouched");
}

function frame(time: number): boolean {
  const changed = appearance.frame(time);
  frames.value++;
  if (frames.value === 2) {
    check();
  }
  if (frames.value === 8) {
    for (const id of samples) {
      const box = bounds(id)!;
      print(`sample ${id}=${box.x},${box.y},${box.width},${box.height}`);
    }
    print("ready");
  }
  return changed || frames.value < 10;
}

export default (
  <window title="Accent check" w={420} h={460}>
    <main
      className={appearance.className() + " accent-app"}
      style={appearance.style()}
      onFrame={frame}
    >
      <button id="text" className="mui-text ink">
        MMMM text
      </button>
      <button id="outlined" className="mui-outlined ink">
        MMMM outlined
      </button>
      <a id="link" href="#x">
        MMMM link
      </a>
      <div id="on-surface" className="surface">
        <a href="#y">MMMM on a surface</a>
      </div>
      <p id="step" className="mui-current-step">
        MMMM step
      </p>
      <button id="selected" className="mui-menu-item" aria-selected="true">
        MMMM selected
      </button>
    </main>
  </window>
);
