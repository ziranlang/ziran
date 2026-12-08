# System appearance

`system.ts` reads the live platform appearance through the optional `theme`
service. Importing `types.ts` only is host independent. The provider returns
explicit `ready`, `unavailable` or malformed-protocol results. A missing host is
never reported as a synthetic light theme.

The shared contract includes the actual window, text, control, field, border,
accent and selection color pairs, disabled text, font family/size/weight,
light/dark appearance, high contrast and reduced motion. Colors are opaque sRGB
hex values; sizes use the renderer's logical pixels. The reader validates every
field and never stores a platform object in guest code.

* Linux uses GTK 3 settings and computed widget styles. It follows the configured
  GTK theme, named colors and font, XSettings changes, disabled animations and
  high contrast theme names. GNOME's explicit color-scheme preference is honored
  unless `GTK_THEME` supplies an explicit toolkit override. Hidden style probes
  never create a visible GTK window. Toolkit transparency is composited against
  its actual background. GTK initialization does not change numeric locale.
* Android reads current configuration, system Material attributes and font scale.
  Android 12+ uses the system dynamic accent resources. Foreground contrast for
  the accent uses sRGB luminance. Older supported Android versions use the OS
  accent. System high-text-contrast and animator-scale settings are read anew.
* Browsers expose CSS system colors, the system menu font and live media queries.
  They may restrict access to the desktop's GTK palette or accent for privacy;
  this provider reports the browser's actual exposed semantic colors. Dedicated
  `AccentColor` pairs are used where the browser implements them; otherwise the
  OS selection pair supplies the application's accent role.

The contract does not promise GTK's widget shapes, CSS rules or native widget
implementations. Material remains the UI component system. The adapter in
`../mui/system.ts` maps these values into Material tokens; it also scales type
metrics and preserves the platform's accent/selection foregrounds.

```tsx
import "../../modules/mui";
import {systemTheme} from "../../modules/mui/system";
const appearance=systemTheme();
export default <window title="App" w={700} h={800}>
  <main className={appearance.className()} style={appearance.style()}
    onFrame={appearance.frame}>...</main>
</window>;
```

The frame callback checks for changes at most every 250 ms while the scope is
rendered; it avoids a reactive redraw when nothing changed. Callers can inspect
`result` for errors and `theme` for the current Material mapping. An unavailable
system theme has no generated palette and its scope remains hidden instead of
silently substituting a different theme. A caller's explicit `ThemeOptions.mode`
selects a manually configured Material theme; leaving it absent follows the OS.
