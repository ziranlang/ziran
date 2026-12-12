# Building a screen with TSX and CSS

Start with the screen closest to the interaction you need. Each example runs
from the root checkout with `./ziran run examples/NAME/main.tsx`.

| Example | What to try | Pattern to reuse |
| --- | --- | --- |
| [Morning poll](../examples/react/main.tsx) | Vote, then reverse the order | A keyed `component` owns each counter. Its state follows the choice. |
| [Field guide](../examples/trails/main.tsx) | Swipe, save a route, change theme or reduce motion | The parent owns selection. The carousel owns gesture and transition timing. |
| [Account forms](../examples/account-forms/README.md) | Edit an invalid value, submit, then correct it | Controlled fields, semantic submit, validation and focus. |
| [Material controls](../examples/mui/main.tsx) | Change density, open a menu and compare disabled states | Signals, theme tokens and separately imported widgets. Run `../../ziran install` in `examples/mui` first. |

## Compose the screen

Use stable IDs for items, one state owner per choice, and ordinary CSS classes.
A small view with no hooks can be a plain function. Wrap a stateful child in
`component` and mount the top-level function using `createRoot`.

```tsx
import { component, createRoot, useState } from "ziran/react";
import { Button, Typography } from "ziran/mui/material";
import "./screen.css";

const Bookmark = component((props: { name: string }) => {
  const [saved, setSaved] = useState(false);
  return (
    <Button variant="contained" onClick={() => setSaved(!saved)}>
      {saved ? "Remove " + props.name : "Save " + props.name}
    </Button>
  );
});

function Routes() {
  return (
    <main className="mui routes">
      <Typography variant="h5" component="h1">Routes</Typography>
      <Bookmark key="ridge" name="Sunrise Ridge" />
    </main>
  );
}

const render = createRoot(Routes);
export default <window title="Routes" w={393} h={745}>{render()}</window>;
```

```css
.routes {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 16px;
  padding: 24px;
  background: var(--mui-surface);
  color: var(--mui-text);
}
.routes button {
  width: 100%;
  max-width: 480px;
  min-height: 48px;
}
```

Hooks run in a fixed order during the component render. A lazy list, transition
or signal callback may run later. Pass it values or a pure view, keeping hooks
in the mounted parent. Keep expensive work and writes out of render. When an
account changes, reset transient state using the account key or carousel scope.
Use the existing app's translation service for labels and accessible names.

## Style and package the view

Import theme CSS before app overrides. Start with the spacing, surface and text
tokens in [Material](../modules/mui/README.md). Constrain the content width on
large windows. Let headings wrap and keep navigation operable when a translated
label grows. Keep the primary action in a stable position across slides. Supply
a label for every icon-only control and a visible focus state for keyboard use.

Use `ziran/mui/material` for the component facade. For a signal-driven screen
using a small set of widgets, import the matching entries and their theme
resources as shown in the Material controls example. `ziran/mui/carousel`
includes its own component styles. Its `render` callback may be called for two
slides during a fade. Keep interactive controls outside it. Package dependencies
and local links are described in [Packaging](packaging.md).

## Check the result

```sh
./ziran check examples/trails/main.tsx
./ziran run examples/trails/main.tsx
./ziran build examples/trails/main.tsx --target web -o examples/trails/build/trails-web
npm run coverage:ui
```

Use a private test display for the native window. Review a 320-pixel window, a
normal phone and a wide window. Check wrapping, touch targets, dark theme,
keyboard focus, vertical scrolling during a swipe, reduced motion and repeated
navigation. On Android, verify the first frame and the settled screen on the
device. A browser screenshot cannot reveal GTK overrides or Android density changes.

The strict [coverage suite](../tests/coverage/README.md) fails for any untested
or failing feature in the pinned inventories. React and Material compare selected
behaviors with the reference libraries in Chromium. CSS uses native parsing,
cascade and computed style probes. A green report establishes coverage of those
cases. It cannot certify every prop, CSS combination or rendered pixel.
