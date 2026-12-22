# react-three-fiber and three.js in Chromium

Run from the SDK root with its locked npm packages, web compiler prerequisites,
Xvfb and Chromium installed. `CHROMIUM` can point to a specific browser binary.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 tools/private-display npm run bench:three -- --json /tmp/three-benchmarks.json
```

Use `--parity-only` instead of `--json ...` to run every app once on both
runtimes and check state, canvas and pixel parity without producing a timing
report. A failed assertion, missing import, page error, timeout or invalid
sample stops the run.

## Shared source

Every `app-*.tsx` file in this folder is written once against the ordinary
`react`, `three` and `@react-three/fiber` packages. The runner rewrites only
those three import specifiers (to `modules/react`, `modules/three/three` and
`modules/three/fiber`), checks that the substitution reverses exactly, and
type-checks the same source twice: against the npm packages, and against the
SDK modules through `tsconfig.ziran.json`. The two entry points in `harness/`
adapt each runtime's mounting API. Production React DOM, three.js and
react-three-fiber use an esbuild bundle with automatic JSX, minification and
production mode. `./ziran build --target web` packages the same app into the
minified web host plus the ZX image, the WebGL worker module and the WASM
runtime; the size table counts all five files on that side and both files on
the React side.

## Adding an application

1. Add `app-<name>.tsx` in this folder, importing only `react`, `three` and
   `@react-three/fiber`. Render one `<Canvas>` plus a `#clicks` and a `#frame`
   paragraph like the existing apps, and stop advancing state at a fixed frame
   (the constant `FREEZE`) so the end pose is a pure function of the frame
   number.
2. Add `app-<name>.json` next to it:
   - `title`, and `canvas` with the CSS `width`/`height` of the canvas;
   - `ready`, a DOM expression that holds at the first rendered frame;
   - `steps`, ordered canvas clicks with `name`, `work`, `at` (click position
     as `[x, y]` fractions of the canvas box) and `until` (DOM expression that
     holds once the click was applied);
   - `freeze`, the DOM expression that holds at the stop frame;
   - `frames`, the counter element `id` plus the `from`/`to` frame numbers the
     runner uses for the per-frame interval;
   - `pixelTolerance`, the largest per-channel RGB difference that still
     counts as a matching pixel.
The runner picks both files up in name order; nothing else changes.

## Parity

Both runtimes must report the same app state (`#root` inner text), the same
canvas box size as the manifest, and the same rendered image. The runner
takes an element screenshot of the frozen canvas on each side at device
pixel ratio 1, decodes both PNGs, and compares pixel by pixel. A pixel
matches when its largest per-channel difference is at most the manifest's
`pixelTolerance`; the comparison passes when at least 99% of pixels match.
The report records the exact match ratio, mean and maximum differences, so
stricter thresholds can be read off the raw output.

## Timing

- One headless Chromium process loads both builds from the same loopback HTTP
  server. Each sample uses a new browser context with device pixel ratio 1 and
  an uncached, uncompressed load. No network or CPU throttling is applied.
- Startup is navigation start to the first mutation checkpoint where the
  manifest's `ready` expression holds, that is, to the first rendered frame.
- Each step is a real `page.mouse.click` at the manifest position on the
  canvas; a window-level `pointerup` capture listener starts the interval —
  the web scene canvas prevents the default pointerdown and with it the
  derived `click` — so the raycast, state update and DOM reflection are
  inside it on both runtimes.
- Frame cost samples every frame number the counter reports through a page-side
  mutation observer, then divides the elapsed time between frames `from` and
  `to` by the number of intervals. That is the DOM frame-counter interval - the
  app's render cadence as observed from the page, not the compositor's
  presented frame rate: a runtime that renders faster than the display
  refreshes reports sub-frame intervals, so a median like Ziran's ~2 ms beside
  React's ~16.7 ms 60 Hz cadence is not proof of compositor-presented FPS on
  either side.
- In each of four pairs, each app has two warmup visits followed by five
  measured visits per runtime; starting order alternates between visits and
  between pairs. The report shows medians and nearest-rank p95 of 20 samples
  per runtime and workload, with `reactToZx` above one meaning Ziran was
  faster.

## Construct coverage

The shared sources exercise, unchanged on both runtimes: the `<Canvas>` and
`camera`/`style` props, `useFrame` with per-frame transform animation,
`useState` updates from canvas clicks, raycast `onClick` on meshes,
`meshStandardMaterial`/`meshLambertMaterial`/`meshBasicMaterial`,
`boxGeometry`, `sphereGeometry`, `cylinderGeometry`, `circleGeometry`,
`planeGeometry`, a `<bufferGeometry>` with `bufferAttribute` children built
from `Float32Array`/`Uint16Array` typed arrays and an index attribute,
ambient and directional lights, `<color attach="background">`, and the
`side={DoubleSide}` constant imported from `three`.

Ziran gaps that would make a react-three-fiber app fail unchanged today:

- The element set covers the tags listed in `modules/three/README.md`. Geometries
  outside that set, for example `torusGeometry` or `torusKnotGeometry`, are not
  available, and neither are `text`-like helpers.
- `useThree`, `useLoader`, `createPortal`, `<primitive>`, suspense/lazy loading
  and `attach` targets other than the documented scene attributes have no Ziran
  implementation. An app using them must be split around those constructs; the
  benchmark apps above avoid all of them.
- `onPointerOver`/`onPointerOut` are not dispatched (the pointer handlers that
  exist are listed in `modules/three/fiber.tsx`).
- Typed arrays passed as `bufferAttribute` data are supported for every
  real-valued kind (`Int8Array` through `Float64Array`, including
  `Uint8ClampedArray`); `BigInt64Array`, `BigUint64Array` and `DataView`
  are rejected with a needs-a-real-valued-typed-array error.

Everything the two benchmark apps use runs unchanged; no Ziran-only code path
exists in the shared sources.
