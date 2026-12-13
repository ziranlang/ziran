# Native visual rendering

From the Ziran checkout, run

```sh
tests/coverage/rendering/run
```

This sequential Linux measurement needs Ziran's native build dependencies,
Xvfb, xauth, Python 3.11+ with Pillow and python-xlib, DejaVu Sans Mono and
Mesa software EGL/GLES 3. The launcher clears desktop settings and creates a
private X server. It builds the checkout's compiler and runners with `-j1`,
then builds three temporary ZX images. It reads only the child windows in
its own 360px and 1080px X11 hosts. The CSS and SVG fixture is 680px high,
the perspective scene 240px and the native DOM canvas bitmap 80px.

`checks.py` derives expectations separately from the fixtures. Solid regions
must have the exact bounds and pixel count. Curves use points away from
antialiased edges. Text tests measure dark ink, glyph advances and line breaks.
Animation samples distinguish intermediate motion, final fill and a paused
negative delay. The Three.js constructor scene uses a 90° perspective camera,
flat unlit materials and overlapping geometry. Canvas uses RGBA scan lines
from `getImageData`, so it measures the bitmap independently of X11.

The command writes `/tmp/ziran-rendering.json` after a complete measurement
with stable source hashes. Its `base` is the checkout revision at the start.
The input hashes also cover uncommitted compiler, renderer, module and fixture
sources. Observed differences are `fail` results. An unavailable EGL target
leaves its scene checks `unresolved`. The command exits successfully when
measurement completes, including when it detects rendering differences.

## Computed property comparison

```sh
tests/coverage/rendering/properties
```

This separate command writes `/tmp/ziran-properties.json`. It needs the
checkout's Node dependencies and Chromium on `PATH` (or `CHROMIUM` set to
its executable). It starts one private browser, then runs a single compiled
ZX image through `build/ziran-run` in sequential batches of 24 cases.

The inputs are the 426 `supports-*` and 100 `query-*` positive declarations
in `../css/property_queries.ts`. Chromium chooses a distinct control using
Webref grammar keywords and representative CSS values. Both engines execute
`cascade.mjs` to measure the winning value, the competing declaration after
class removal and the restored value. `all` and `timeline-trigger` use the
`display` and `timeline-trigger-name` longhands because their shorthands
have no computed serialization on the test element.

A pass requires the same three computed strings and a visible change in the
browser's computed value. If Chromium rejects the input or cannot provide a
stable contrast, the case records the native reading as unresolved. These
comparisons cover the native DOM's CSSOM behavior. The X11 measurements above
cover actual window painting separately.
