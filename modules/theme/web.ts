// CSS system colors are read from a detached, hidden probe that has no app CSS.
// Match-media values are read again for each request, including live changes.
export function prepare() {
  const probe = document.createElement("div");
  probe.style.cssText =
    "all:initial;position:fixed;visibility:hidden;pointer-events:none;contain:strict;font:menu";
  document.documentElement.appendChild(probe);
  function rgb(value: string): string {
    const match =
      /^rgba?\(\s*(\d+(?:\.\d+)?)\s*[, ]\s*(\d+(?:\.\d+)?)\s*[, ]\s*(\d+(?:\.\d+)?)/.exec(
        value
      );
    if (!match) {
      throw Error("Unsupported system color");
    }
    return (
      "#" +
      match
        .slice(1, 4)
        .map((channel) => Math.round(Number(channel)).toString(16).padStart(2, "0"))
        .join("")
    );
  }
  function color(name: string): string {
    probe.style.color = "";
    probe.style.color = name;
    if (!probe.style.color) {
      throw Error("Unavailable system color");
    }
    return rgb(getComputedStyle(probe).color);
  }
  return {
    call: (input: string): string => {
      try {
        if (JSON.parse(input)?.op !== "read") {
          return '{"state":"error","error":"protocol"}';
        }
        const dark = matchMedia("(prefers-color-scheme: dark)").matches;
        const highContrast =
          matchMedia("(forced-colors: active)").matches ||
          matchMedia("(prefers-contrast: more)").matches;
        probe.style.colorScheme = dark ? "dark" : "light";
        const style = getComputedStyle(probe);
        const colors = {
          window: color("Canvas"),
          text: color("CanvasText"),
          surface: color("ButtonFace"),
          surfaceText: color("ButtonText"),
          field: color("Field"),
          fieldText: color("FieldText"),
          border: color("ButtonBorder"),
          accent: color("Highlight"),
          accentText: color("HighlightText"),
          selection: color("Highlight"),
          selectionText: color("HighlightText"),
          disabledText: color("GrayText")
        };
        // When the browser exposes the system accent, use its dedicated pair.
        if (
          CSS.supports("color", "AccentColor") &&
          CSS.supports("color", "AccentColorText")
        ) {
          colors.accent = color("AccentColor");
          colors.accentText = color("AccentColorText");
        }
        return JSON.stringify({
          state: "ready",
          theme: {
            source: "browser",
            name: "Browser system appearance",
            mode: dark ? "dark" : "light",
            highContrast,
            reducedMotion: matchMedia("(prefers-reduced-motion: reduce)").matches,
            fontFamily: style.fontFamily,
            fontSize: parseFloat(style.fontSize),
            fontWeight: Number(style.fontWeight),
            colors
          }
        });
      } catch {
        return '{"state":"error","error":"unavailable"}';
      }
    },
    dispose: () => probe.remove()
  };
}
