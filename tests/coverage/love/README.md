# LÖVE API coverage

This suite measures the production LÖVE C implementation through compiled Lua,
separately from Lua language coverage. The complete pinned 11.5 API inventory
includes modules, object types, functions, callbacks, declared methods, enum
domains and enum values. Object checks construct instances and verify their
identity and inheritance. Domain checks exercise values through consuming APIs.
Variants and inherited methods are not counted again. Passing a case does not establish full API compatibility.

The command first checks the other languages with `languages.ts`. TypeScript,
JavaScript, Python, C and Java all import `modules/love/love.ts`, so every
function, method and callback of the inventory must be declared there; missing
ones are listed by name and the command fails. The same small game in
`languages/` then runs natively in all six languages and must print the same
lines. `languages/values.ts` checks lists and records in both directions. Run
only this part with `node tests/coverage/love/languages.ts`. A declaration alone
does not prove that a function works from that language.

The focused fullscreen test sends keyboard events to the game canvas. It checks
both the game's reported state and the browser's fullscreen element. Run the
interpreter and ahead-of-time builds of the same image from the SDK root.

```sh
(
  set -eu
  export ZIRAN_ROOT="$PWD" ZIRAN_WEB_WAITS=0
  work=$(mktemp -d)
  trap 'rm -r "$work"' EXIT
  build/ziran-compile build tests/coverage/love/fullscreen.lua -o "$work/game.zx"
  for mode in 0 1; do
    ZIRAN_WEB_AOT=$mode build/ziran-compile build "$work/game.zx" --target web -o "$work/view$mode/index"
    node tests/coverage/love/fullscreen.mjs "$work/view$mode"
  done
)
```

Run `npm run coverage:love -- --output /tmp/ziran-love.json`. This requires the
Linux native build dependencies in `modules/love/native.json`, its audio service
packages, `Xvfb`, `xfwm4`, `xmessage`, `xprop`, `xdotool`, `timeout`,
PulseAudio with the null sink, remapped source and native protocol modules,
Emscripten and Chromium (`CHROMIUM` overrides its executable).
The file-drop case transfers a binary file with Xdnd on the private X11 display
using the shared `../raylib/drop.c` source. Chromium receives a file from the
scratch directory through `Input.dispatchDragEvent`. Both hosts check the
filename, binary contents, stream position, reopening and release after dispatch.
Native window operations use a private display. The browser uses a private
headless profile and WebGL2 software rendering. The Lua
fixture is imported by a TS entry so it can finish without the default game loop.
Build/runtime failures abort measurement; assertion failures remain in the report.
Every registered case runs on native Lua/C and browser C/Wasm, and passes only
when both backends pass. Explicit driver settings assert each host's OS and
screen-keyboard behavior. Browser results come from the generated page and
its production providers, not the JavaScript ZX interpreter.
The shared runner also includes this suite in `all` and `publish`, or selects it
with `node tests/coverage/run.ts love`.

Cases check pixel buffers, clipped and overlapping copies, callback results and
errors, global and independent random generator state, all Transform and
BézierCurve methods (including matrix layouts, composition, inverse round trips,
control-point wrapping, derivative values and subdivided polygons), graphics
transforms and state, canvas targets,
quad geometry, input queries, event queues and timer/window queries.

Drawing cases sample RGBA8 canvas pixels after geometry, blending,
texture uploads, wrapping, filtering, scissoring, and mesh draws. They check
cropped readback, nested render targets, callback arguments and restoration
after errors. Samples away from shape edges avoid device-specific raster
rounding. A shader distinguishes adjacent RGBA16 channel values before and
after a one-pixel update to a mipmapped 2D texture. It checks the updated
pixel and its untouched neighbor at the base level. These samples do not
establish support for every texture format, mip level or multisampling mode.

Particle cases check individual controls, cloning, buffer limits, emitter states,
quad lists and emission modes. Canvas samples check a moving emitter trail,
acceleration, color interpolation and transforms. Font cases read back glyph
pixels at left, center and right alignments and check wrapping and metrics
without requiring the two hosts to use identical fonts. System limits describe
the current graphics context. These queries do not exercise every texture type.

Physics cases exercise standalone shapes in pixel and meter coordinates. They
check convex hulls, chain adjacency, rotations, point tests, mass and inertia,
ray fractions and normals. Dynamics and joint cases cover integration, forces,
contact filters and callbacks, world queries and the eleven joint types. These
examples do not establish numerical equivalence to Box2D.

Renderer cases sample depth and stencil tests, stencil actions, mesh edits,
culling, winding, indexed draws and sprite batches. Raster cases check glyph
metrics, LA8 pixel bytes and retained text layout. Controller cases exercise
mapping round trips without requiring a connected gamepad.

Sound cases use in-memory interleaved PCM and a small WAV with a partial last
block. They check channel numbering, binary samples, seeking and independent
decoder cursors. Audio assertions cover playback, source controls, queueing, filters, effects
and capture. A private PulseAudio server connects the two hosts to a null sink
and its monitor. The browser receives a trusted keyboard event through CDP.
The suite never needs a desktop microphone or speakers. These checks do not
measure acoustic quality or establish numerical equivalence to OpenAL.

The native X server has RandR disabled to exercise unavailable orientation
metadata. Chromium emulates four display rotations. The window manager handles
minimize, maximize and restore requests. A second private window takes focus
while the runner observes the game's attention request. Power cases separately
query the host and decode recorded Linux battery telemetry. Controller tests use
programmable devices. Channel tests exercise cooperative scheduling, delivery
receipts, blocking operations, atomic updates and error propagation.

The image, font and video cases use small encoded images, bitmap fonts and an
Ogg Theora clip. They check pixel changes after drawing and seeking. Data and
archive cases include digest vectors, binary layouts, invalid inputs and ZIP
mount ordering.

Compressed image cases build 2D KTX 1.1 files in both byte orders and check
all 36 [LÖVE compressed format names](https://github.com/love2d/love/blob/11.5/src/common/pixelformat.cpp).
They check block sizes, metadata, level boundaries, binary copies, truncated
files and rejection of invalid dimensions. The `PixelFormat` cases compare the
active context's capability table with actual image creation, including explicit
errors for unsupported formats. A DXT1 texture with four mip levels must draw
red and green pixels on both hosts. The suite does not require every GPU to
decode all 36 formats or cover DDS, PVR containers or KTX 2.

Filesystem cases use a temporary native `XDG_DATA_HOME` and the browser's
private profile. They check identity isolation, the browser save mount, file
metadata filters, nested paths, binary strings and `FileData`, partial reads,
open modes, iterators, cursor ownership and write visibility across flushes.
They do not exercise persistence across browser restarts, packaged resources,
symlinks or native device files. The stream expectations follow the LÖVE 11.5
[File bindings](https://github.com/love2d/love/blob/11.5/src/modules/filesystem/wrap_File.cpp).

Keyboard cases exercise every released 11.5 KeyConstant and Scancode name in
both query argument forms, reject invalid names and verify setter errors. The
private hosts have no keys held during these vocabulary cases; they do not
establish physical delivery of every hardware key or every keyboard layout.

Refresh the reference with `python3 tests/coverage/love/refresh.py --lua /path/to/lua`.
The script pins the community API commit and records the archive SHA-256. Its
keyboard glossary is reconciled with the official 11.5 runtime's string maps,
also pinned and hashed: 191 KeyConstant and 241 Scancode names replace the
incomplete 144/194 lists. This adds 103 missing names and records nine obsolete
SDL 1 key names in `excluded`, with explicit reasons. The resulting 1,774 entries
plus 19 modules, 56 object types and 58 enum domains total 1,907 features.

Case registration uses JSON-compatible double-quoted string literals so the
runner can discover exact IDs, including quote and backslash key names, before
building either backend. Every discovered case must appear in both results.

Publish measured evidence with `scripts/site_coverage.py capture love`, run the
suite, then `website/scripts/site_reports.py update` (see `website/site/README.md`). Capture and
measure with the same environment and current source tree.

Event cases invoke the public default `love.run()` frame function and exercise
configuration, load arguments, update/draw ordering, quit vetoes, exit status,
handler overrides and unknown-event errors. They push events through the real
queue and check callback arity, argument order, nil padding, replacement and
multiple return values against the [11.5 handlers](https://github.com/love2d/love/blob/6eb8d546736d5915a8b5af30b2cf33456dfdcb1a/src/modules/love/callbacks.lua).
Opaque arguments check identity only. The cases do not establish hardware input,
file-drop or thread support. The legacy shorthand event names remain untested.
