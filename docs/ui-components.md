# Building a screen with TSX and CSS

Native hosts expose editable fields to Android autofill on API 26 and later.
Give inputs stable `id` values and standard `autocomplete` hints such as
`username`, `current-password` or `new-password`. Disabled, read-only and
`autocomplete="off"` controls are excluded.

A form's `onSubmit` event includes `submitted()`. Call it only after the
operation succeeds, including any asynchronous authentication. Validation,
clicking Submit, cancellation and closing a dialog do not signal success.
C99 UI hosts can use the same `zx_ui_form_submitted()` hook. Android commits
the autofill session on that signal and retains entered values across early
programmatic clears until submission or cancellation.

Start with the screen closest to the interaction you need. Each example runs
from the root checkout with `./ziran run examples/NAME/main.tsx`.

| Example | What to try | Pattern to reuse |
| --- | --- | --- |
| [Morning poll](../examples/react/main.tsx) | Vote, then reverse the order | A keyed `component` owns each counter. Its state follows the choice. |
| [Field guide](../examples/trails/main.tsx) | Swipe, save a route, change theme or reduce motion | The parent owns selection. The carousel owns gesture and transition timing. |
| [Account forms](../examples/account-forms/README.md) | Edit an invalid value, submit, then correct it | Controlled fields, semantic submit, validation and focus. |
| [Material controls](../examples/mui/main.tsx) | Change density, open a menu and compare disabled states | Signals, theme tokens and separately imported widgets. Run `../../ziran install` in `examples/mui` first. |
| [Folder](../examples/desktop/main.tsx) | Show hidden files, refresh and change a file outside the window | A hook owns a paged directory, polls changes and releases it on unmount. Set `ZX_NAMESPACE_ROOT` before running on Linux. |
| [Shell](../examples/terminal/main.tsx) | Run `echo hello` in the shell, then enter `hello` in Find | An effect owns a session. The same screen explains when the host cannot run a local shell. |

## Check components with the app’s renderer

For a project that mounts through React DOM, set the renderer in `ziran.toml`
so `ziran check src/Component.tsx` sees the same event types and JSX semantics
as the complete app. Use an exact [package mapping](packaging.md) or a locked
entry such as `ziran/react/client`.

```toml
[jsx]
renderer = "react-dom/client"

[imports]
"react-dom/client" = "ziran/react/client"
```

The compiler reads the entry’s exported `JSXRuntime` and `JSXEvent` types.
The application still imports `createRoot` to mount the UI. A conflicting
renderer is an error. Omit `[jsx]` for native ZX views. Without this setting,
only a value import of a renderer declaring `JSXRuntime = "preserve"` changes
how JSX is compiled.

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

## Default colors

A page starts as in a browser: black text on a white window. A button or
field without a background gets one that suits its text.

- `bg` on the window changes only the background. Give a dark page a text color too,
  for example `color="#fff"` on its first element.
- `color-scheme: dark` on `:root` or on the first element turns the defaults around:
  white text on dark gray. `light dark` follows `prefers-color-scheme`.
- The theme of the desktop alone changes nothing on the page. Controls with
  `appearance: auto` are drawn by the desktop, with its text color on its background.
  A GTK theme also draws range inputs and progress bars that have it.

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

## Use a desktop service

The [Folder example](../examples/desktop/main.tsx) is a complete screen with a
[small stylesheet](../examples/desktop/screen.css). `createRoot(App)` returns a
function. Call it inside `<window>` to mount the screen. Use `useState` for the
hidden-files choice, `useRef` for the live directory and `useEffect` for its
lifetime. A changed path or hidden-files choice closes the old subscription
before opening the new one. Unmount releases the last subscription.

In a packaged app, import `openDirectory`, `tickDirectory`, `refreshDirectory`
and `closeDirectory` from `ziran/namespace/directory`. Add `ziran/namespace`
to `ziran.toml` and run `ziran update`. The source example uses relative SDK
imports so it can be built directly in the checkout.

```tsx
const [hidden, setHidden] = useState(false);
const folder = useDirectory("/", hidden);
return (
  <main onFrame={folder.advance}>
    <Button onClick={() => setHidden(!hidden)}>
      {hidden ? "Hide hidden" : "Show hidden"}
    </Button>
    <p role="status">{folder.status}</p>
  </main>
);
```

`useDirectory` is the example's adapter. `onFrame` passes a monotonic time in
milliseconds. Advance the model once and return whether the view changed.
Returning `false` preserves the view; other ordinary results request a rebuild.
A mounted element may return `{bindings: true}` to reevaluate its live property
and child producers through the shared UI engine. Styles, text and accessibility
values update at their exact values without evaluating the application root.
Use functions for changing values; values calculated while constructing the
component remain snapshots. Structural changes use normal reconciliation.
Changes outside this subtree still require the ordinary update result.

A native `onPointerUp` handler can return
`{refreshBindings: ["day-cell", "progress", "balance"]}` to refresh several
independent mounts before one layout. Use stable, unique IDs and live producers.
Include every affected control. A missing target, a changed element structure
or an additional hover callback requests normal reconciliation. Leave the
result unspecified when navigation, a dialog or another screen can change.

On a retained Three frame (`{scene: true}`), a `<group suspendWhenHidden>`
with `visible` set to boolean `false` skips refreshing its descendants. The
first visible frame evaluates their current bindings before drawing or picking.
Use this only for pure bindings that can resume at any timestamp. Keep clocks,
audio and other work that must run while hidden outside the group. The group
itself still refreshes, and initial builds still mount its children.

A callback may return `{nextFrame: time + delay}` when it promises that no work
is needed before that absolute monotonic timestamp. Combine `nextFrame` with
`bindings`, `textRow` or another retained update when publishing work too.
Every rendered callback must supply a future deadline before a visible player
can sleep. A missing or expired deadline keeps display cadence. Ready native
tasks, motion, input and deferred editor reconciliation can wake it sooner.
Use the callback's millisecond clock, never wall time. A normal rebuild or
removal discards the mounted callback's promise. Replacing a callback through
retained bindings also discards its previous promise. Keep animation and pending
audio/transfer pumps at display cadence unless their own deadline is known.

`{nextFrame, paint: true}` draws the window again as it stands, for a picture that has
arrived.

Next to `nextFrame`, a callback may name a page to build ahead of its first visit:
`{nextFrame, prepare: () => { page.value = "two"; return () => { page.value = "one"; }; }}`.
The host calls `prepare` at rest, builds the page without showing it, and goes back
with the returned function. Styles, texts and pictures are then ready when the page is
opened. It doesn't call `prepare` while the window holds a press, focus, a dialog, a
popover, a scroll offset or a running animation, nor within a second of a touch. A
touch on Android ends the work: the returned function gets `false` then, and the page
can be asked for again. Ask for one page at a time, the likeliest first.

```tsx
let started: number | undefined;
let elapsed = 0;
const duration = 30000;
<div onFrame={(time) => {
  if (started === undefined) started = time;
  elapsed = time - started;
  return {bindings: true};
}}>
  <LinearProgress id="elapsed" label={() => "Elapsed"}
    value={() => elapsed / duration * 100} />
  <p>{() => elapsed.toFixed(2)}</p>
</div>
```

A container with `overflow-y:auto`, `scroll` or `hidden` may instead return
`{scrollY: number}`: finite absolute logical pixels, truncated toward zero and
clamped to its scroll bounds. If the same frame lays the scene out again, the new
bounds count. `{scrollY, changed: true}` also builds the tree again, so new contents
and their scroll position appear in one picture. Eligible native scenes retain the tree
and layout while moving paint, clipping and input geometry together. Scroll
observers and ineligible scenes retain their normal update behavior. The web
host sets the same container's scroll position.

Any element may return `{transform: string}`, `{opacity: number}` or both. The
transform is a CSS transform list. The values replace those of its style until the
element is built again, so its style must produce the same values. A native scene
that already draws the element transformed moves it without styling or layout.

`onWheel` also accepts `{handled: boolean, changed: boolean}`. `handled` consumes
the event (preventing native scrolling and propagation); `changed` requests a
view rebuild. Use `{handled:true, changed:false}` when a later frame will apply
the model's scroll position. Legacy boolean wheel results keep their behavior:
`true` consumes and rebuilds, while `false` permits default scrolling and refresh.

On Linux and Windows each step of the wheel calls `onWheel` and moves the contents at
once. `onScroll` is called once per frame, with the last position.

`loading` describes the remaining pages. `error` and `watchError` distinguish
an unreadable directory from a failed subscription. File jobs can run across
frames in the same way. Call `stepFileJob` with a small budget and read
`results` when `status` leaves `running`. Cancel remaining work on disposal.
The [namespace API](https://git.waozi.xyz/ziran/namespace/src/branch/master/README.md)
explains revisions, paths, limits and partial completion.

### Add Find to a terminal

The [Shell example](../examples/terminal/main.tsx) creates a session in an
effect and releases the pool when the component unmounts. Run it on Linux with
`./ziran run examples/terminal/main.tsx`. The shell starts in `/tmp`.
In an installed project, use `ziran/terminal/view` for `TerminalView` and
`ziran/terminal/terminal` for `capabilities`, `open`, `profile`, `find` and
`dispose`. `TerminalView` owns polling and input by default. Pass `poll={false}`
when a parent already polls all tabs. If the screen uses hooks, keep the view
in `useMemo` with `[session]` so a query edit preserves the current frame.
Give it a positioned container to keep the image inside its measured bounds.

Keep the query in `useState`. A text input calls `onInput` with the new string.
Use the same handler for Enter and the Find button. `find(pool, id, query, 1)`
selects and reveals the next match. Use `-1` for the previous match.
The [terminal API](https://git.waozi.xyz/ziran/terminal/src/branch/master/README.md)
documents view events and display-free replay, including the byte and history limits.

### Host support

| Public entry | Linux | Browser using the same ZX image |
| --- | --- | --- |
| `ziran/namespace/filesystem`, `directory`, `operations` | Explicit `ZX_NAMESPACE_ROOT`, paged scans, byte streams, inotify and Trash | Browser filesystem, paged scans and streams. No inotify or desktop Trash. |
| `ziran/desktop/desktop` | GIO file handlers and volumes, GTK 3 chooser, icons and thumbnails. Independent windows require a standalone GUI executable. | `desktopCapabilities()` reports false flags. An operation returns `unsupported`. |
| `ziran/clipboard/clipboard` | File offers and drops on X11. Use `fileCapabilities()` to query each direction. | No desktop file offers or drops. |
| `ziran/process/command` | Argument words and environment of the invocation | URL argument words and an environment supplied by the embedding page |
| `ziran/terminal/engine` | VT replay, selection, search and reply bytes without a display | Same ZX engine and no shell dependency |
| `ziran/terminal/terminal`, `view` | Local PTY, session files, Pango drawing and input | View loads. Query `capabilities().reason` when the host lacks a PTY or drawing provider. |

Probe a capability before enabling its control. Handle a failed request even
when a capability is present. A user can cancel a chooser, a file can change,
and a mount can go away. Keep launch arguments separate. A name in a listing
is a reversible namespace spelling and must survive the round trip unchanged.
The [desktop contract](https://git.waozi.xyz/ziran/desktop/src/branch/master/README.md)
includes error codes, artwork ownership and the operations that need a display.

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

### Portable pinch input

`onPinch={(event: PinchEvent) => ...}` uses the shared C99 recognizer on native
hosts and in the browser's Wasm provider. Import `PinchEvent` from `ziran`.
The event contains `phase` (`start`, `move`, `end`, `cancel`), viewport focal
`clientX`/`clientY`, cumulative `scale` relative to the start, and focal
`deltaX`/`deltaY` since the previous sample. Scale is finite and bounded to
0.01–100; the application applies its own camera limits. Use `touch-action:none`
on the gesture surface so the browser delivers application pinch input.

A second contact cancels the current one-finger pointer interaction. Pinch
tracks the same two contact identities even if snapshot order changes. Lifting
either tracked finger ends that pinch and starts a fresh `onPointerDown` at the
remaining contact before further pan movement. System cancellation releases
capture. A pinch suppresses its synthesized click. Mouse/pen pointer handlers
retain their existing behavior. Returning `false` avoids a tree refresh, as
with `onPointerMove`.

Removing an active gesture surface or closing its host sends `cancel` to the
retained callback before releasing recognition state, without another refresh.

The implementation extends the existing bounded Android contact transport and
portable pointer capture rather than introducing a platform gesture library.
`src/ui/pinch.h` has no display dependency or allocation. Browser code forwards
real pointer snapshots to that same C99 implementation; it owns no scale math.
The focused fixture is `tests/ui/pinch.tsx`, with native and browser drivers
alongside it.

Build the fixture with `./ziran build tests/ui/pinch.tsx --target web -o
/tmp/ziran-pinch-web/index`, then run `node tests/ui/pinch_browser.mjs`.
Build the native driver with `make -j1 -f tests/ui/pinch.mk
/tmp/ziran-pinch-native`; it opens the same `index-web.zx` image. Run it on a
private display, following the project's GUI test environment instructions.
