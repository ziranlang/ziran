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
