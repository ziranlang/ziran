# Material UI in Chromium

Run from the SDK root with its locked npm packages, web compiler prerequisites,
Xvfb and Chromium installed. `CHROMIUM` can point to a specific browser binary.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 tools/private-display npm run bench:mui -- --json /tmp/mui-benchmarks.json
```

Use `--build-only` to stop after both type-checks and every build, without
starting a browser. Use `--parity-only` instead of `--json …` to run every
interaction once on both runtimes without producing a report. A failed
assertion, missing import, page error, timeout or invalid sample stops the run.

## Shared source

The [gallery showcase](../../../examples/material-gallery/showcase.tsx) and the
`app-*.tsx` files each have a single implementation. The runner rewrites
only the React and Material import paths, checks that the substitution reverses
exactly, and type-checks both sets of components. The two entry points in
`harness/` adapt each runtime's mounting API. Production React DOM and Material UI
use an esbuild bundle with automatic JSX, minification and production mode.
`./ziran build --target web` packages eligible ZX functions in the minified
web host. The browser preloads the full ZX image, including all functions,
in the [ZX format](../../../docs/zx/image.md).
The ZX harness mounts each app in a window. The size table counts HTML,
JavaScript, the complete image and any generated native module and WebAssembly
binary served to the browser. Both runtimes use their default component
styles. The site's surrounding navigation and CSS are outside the test.

## Adding an application

The runner reads every `app-<name>.json` in this folder in name order and pairs
it with the source `app-<name>.tsx` in the same folder. The manifest lists the
`ready` DOM expression and the ordered `steps` (`name`, `work`, `target`,
`until`, optional `key` and `index`). Adding an application means adding those
two files; nothing else changes. A manifest can instead point `source` at a
shared file outside this folder with `staged: true` when that source imports
the SDK modules directly, and `export` names a non-`App` export, as the
gallery showcase does. Set `stylesheet` to the name of a sibling CSS file imported
by the fixture. Both staged sources resolve the same stylesheet. The report
includes its SHA-256 and the React bundle's CSS transfer size. The showcase
checks the rendered card bounds on each runtime before accepting startup.
The sampler spans both columns, with the album and settings side by side below.
ZX draws to a canvas and positions the accessibility elements over it. Their
CSS display property describes the overlay, so it cannot establish grid layout.

## Reading the results

- One headless Chromium process loads both builds from the same loopback HTTP
  server at 1280 × 900. Each sample uses a new browser context and an uncached,
  uncompressed load. No network or CPU throttling is applied.
- In each of four pairs, each app has two warmup visits followed by five measured
  visits per runtime. Starting order alternates between visits and between pairs.
  Each visit tests startup, then runs the same ordered interactions on that page.
- A page-side mutation observer timestamps the first checkpoint with the requested
  DOM state. Startup begins at navigation start. A programmatic click or keyboard
  event starts each interaction in its capture phase. Focus and automation waits
  are outside that interval. Controlled fields must update the app's own summary.
  Dismissing a dialog includes any exit delay before the form leaves the DOM.
- The page shows the median and nearest-rank p95 of 20 samples per runtime.
  Very short times are sensitive to clock resolution and machine load. The results
  describe DOM updates on this machine. They do not measure physical input latency,
  frame presentation, pixel parity or performance in native Android apps.
- Raw output includes every sample, runtime versions, source and artifact hashes,
  and per-file sizes. Gzip sizes sum each file compressed separately at level 9.
  They estimate a cold download and exclude protocol overhead.

## Report summary

For each workload, `summary` gives sample counts, medians, p95, ranges, means
and population standard deviations for each runtime. `muiToZx` divides the
React median by the Ziran median. Values above one indicate a faster Ziran
result. The report also records the SDK compiler's SHA-256 at build time.

Publish a complete report as `website/site/assets/mui-benchmarks.json`. Update the pinned
source links in `website/site/benchmarks.html` with the revision used for that run.
