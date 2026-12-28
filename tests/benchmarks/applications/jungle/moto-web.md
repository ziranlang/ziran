# Jungle web on a physical Moto

Measured 2026-12-28 in the phone’s browser with a 412 × 758 CSS viewport at
1.75 device pixel ratio. WebGL reported PowerVR Rogue GE8320. The tests used
a local HTTP origin over USB reverse forwarding. They exclude public network
latency. No website was deployed.

## Packed picture shelf

Open `/books/picture-books/` in a new tab, then reload on the same origin for
the warm case. Time the WASM size and ready callbacks for the 32 previews
and toolbar resources. The baseline was the single-pack shelf before SDK
`fb7ad7870`. Its 33 dimension notifications consumed 5,878 ms in total
(median 173 ms). Only eight ready callbacks ran within the 15-second capture.
The baseline included a CPU profile over the last part of the run.

With the batched renderer, median notification duration was 0.1 ms. All 33
ready callbacks arrived by 6,135 ms cold and 4,157 ms warm, measured from
navigation. The visible covers, thumbnails and toolbar icons were present.
These are resource milestones, not a measurement of physical screen scanout.

## Where Is Mama?

Run `package_mama` in Jungle’s `tools/video_shelf.py` and serve the resulting
`videos` directory under `/videos/`. The package builds `local/duckling/preview.tsx`
using the normal `-O2` Emscripten host. Story code runs from the ZX image through
the interpreter and live WASM tier. A project list selecting story functions
for ahead-of-time compilation showed no useful throughput gain and was removed.
The scene parser, traversal, WebGL renderer and compositor are compiled C.

Open `/videos/`, wait 2.2 seconds, then tap the disc at CSS point (55, 390).
Use Chrome DevTools Protocol to record the start and return times of
`zx_web_ui_frame` and count WebGL 2 `drawArrays`, `drawElements` and
`blitFramebuffer` calls during each invocation. Count frames with more than
two draws. Divide the number of intervals by the time between the first
and last qualifying calls. This measures scene submissions. It excludes idle
animation callbacks and does not independently confirm every compositor present.
The opening window spans 13–21 seconds after navigation. CPU profiling was off
for the comparisons below. Each row represents one run.

| Opening window | Submissions/s | Median call (ms) | Median interval (ms) | Median draws | Blits per frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Retained story in the earlier mobile stage | 10.55 | 85.7 | 95 | 97 | 1 |
| Hidden shader work removed, separate resolve | 13.24 | 41.3 | 75 | 82 | 1 |
| Packaged film at Jungle `f5edfab0`, combined resolve | 14.47 | 39.9 | 68 | 82 | 0 |

The staged runtime had a 2,848,981-byte WASM file and a 10,826,040-byte ZX
image. Its program load took 892.5 ms, UI open took 227 ms and the first
scene submission started at 9.406 s. The combined build used 2,853,009
bytes of WASM and 10,838,608 bytes of ZX. Corresponding times were 934.1 ms,
253.3 ms and 9.849 s. The improvement was in playback. Startup did not improve
in this pair. The two measurements include the TV animation and disc selection
in the time to first scene.

The first CPU profile of the retained scene attributed 1,290 of 3,132 samples
to querying the viewport. Passing known dimensions removed this synchronization
point, but frame throughput alone barely moved. GPU fences still showed two
queued frames. The combined resolve samples the 1,442 × 2,654 texture at
pixel centers and interpolates between resolved rows for the fractional CSS
height. The WebGL test checks four-sample averaging, fractional rows, context
recovery, unchanged uploads and idle calls.

Jungle `f5edfab0` pins SDK `71669d41d` with Three `40a9829` and compiler
`34bb8266`. The four files in `build/duck-web` compared byte for byte with
those served by the packaged theatre. The full 110-second playback submitted
1,043 scenes in 110.683 seconds (9.41/s). The 60–70 and 90–100 second
intervals measured 7.14/s and 5.35/s respectively, relative to first draw.

## Hidden pond work and pause

The camera could not yet see the bank during some of the most expensive frames.
For the original water plane, the highest y is 0.13. Even if both sines reach
one, `bank <= x - 25.15 + 0.59 * 1.13 + 0.14 + 0.018`. The shader discards
all fragments if the furthest x is below 24.3. The foreground also discards
samples outside both ducks’ horizontal ranges. Testing the story’s track at
60 Hz over seven aspect ratios checked 93,030 pass decisions and identified
11,361 entirely invisible passes. The shader still runs on its original grid
whenever any of those samples can contribute.

The initial culling run submitted 1,169 scenes in 110.694 seconds (10.55/s).
The 60–70 second interval rose to 11.31/s. Visible water at 90–100 seconds
was still expensive at 5.46/s. In the final build the repeated-timestamp check
runs before updating the story clock, including while a translation is paused.
On the phone, pausing at 5.173 seconds held the draw count at 3,793. Seeking
to 94 seconds moved it to 3,909 and it stayed there while paused. After resume
the clock advanced to 95.956 seconds and the count reached 5,099.

A second full run used the pushed Jungle `55f5ad2b` package, with the same
WASM and a 10,839,296-byte ZX image. Program load took 910 ms, UI open took
345 ms and the first scene submission started at 9.638 s. The opening window
measured 14.45/s, median call 37.8 ms, median interval 68 ms, 82 draws and
zero blits per frame. Both complete runs reached the end of the audio clock.

| Final run | Scene submissions/s | Median interval (ms) | 95th percentile interval (ms) |
| --- | ---: | ---: | ---: |
| Full playback, 1,169 submissions over 110.846 seconds | 10.54 | 87 | 184 |
| 60–70 seconds | 11.27 | 88 | 90 |
| 90–100 seconds | 5.45 | 183 | 258 |

The 58 fps goal requires 17.24 ms per frame. The median WASM call alone was
45.4 ms across the film. Visible water is still the slowest sequence. These
measurements leave both execution time and GPU work above the target budget.

## Suspending hidden character bindings

Jungle `945a21bb` pins SDK `22d616f70`. The farm animals, butterfly, ducks,
feet and splash use `suspendWhenHidden` on groups with pure child bindings.
The native test hides a cube for two updates, counts getter calls through
forced collections, then checks picking at its new position when it returns.
The four runtime files in `package_mama` matched the measured web build byte
for byte. WASM grew from 2,853,009 to 2,853,400 bytes and ZX from 10,839,296
to 10,839,396 bytes. Both builds used a 1,442 × 2,654 sample grid.

Each row compares one run per version on the same phone. The first pair ran
until about 29.5 seconds after navigation. The second pair sought to 89 seconds
after the disc animation and measured from 16 seconds after navigation through
about 31 seconds. The phone’s clock rates were uncontrolled.

| Window | Median WASM call before → after (ms) | Scene submissions/s before → after |
| --- | ---: | ---: |
| First draw through roughly 20 s of playback | 38.5 → 35.8 | 12.68 → 12.74 |
| Opening window at 13–21 s after navigation | 36.8 → 35.1 | 14.24 → 14.20 |
| Pond after seek | 50.9 → 32.45 | 5.645 → 5.653 |

In the first pair program load took 927.1 → 925.3 ms, UI open took
253.7 → 246.1 ms and first submission started at 9.597 → 9.528 s. The
callback savings did not produce a meaningful change in frame throughput.

## Limiting foreground water fragments

On a separate diagnostic run, drawing both opaque water passes three times
instead of once raised the median submission interval to 449 ms during the
jump. Two extra sky draws in the next four seconds measured 186 ms. The
phone lacks a WebGL timer query extension, so this comparison includes queue
backpressure and scene changes. It identifies expensive passes without giving
an isolated GPU duration.

The foreground pass discards every fragment outside two boxes. Projecting
their union into the viewport allows GLES to skip the work before running
the shader. The original plane, interpolation, fragment discard conditions
and sample grid are unchanged. Run `node tools/check_pond_bounds.cjs` in
Jungle to check coverage against the live bindings, including backward seeks.

In the same 89-second seek test, the initial experimental scissor reached
8.42 submissions/s. The compiled implementation in Jungle `0e2e9a77`, SDK
`08e1da580` and Three `0eb6512` submitted 123 scenes in 14.780 seconds
(8.25/s, up 46% from 5.65/s). Median WASM call time including WebGL rose
from 32.45 to 51.8 ms. Program load took 899.8 ms and UI open took 232.1 ms.
The packaged output matched all four measured runtime files, including
2,854,033 bytes of WASM and 10,840,560 bytes of ZX. These are single runs.

## Full run from the portrait cabinet

On the Moto e6 play running Android 9 and Chrome 101, Jungle `d06312d5` placed
the 340 × 197.5 CSS pixel screen above a 412 × 343 rack. The idle cabinet
submitted zero GL draws. Tap the center of the case at (206, 553) for this
layout. Dragging it onto the glass also started the film. A separate run
paused at 5.381 s with 3,917 draws, sought to 94 s with 4,033 draws, stayed
there while paused, then resumed to 95.897 s with 5,633 draws.

The uninterrupted run reached 1:50 and stopped drawing. Load took 916.6 ms,
UI open 258.8 ms and first scene submission began at 9.871 s after navigation.
Compared with the full `55f5ad2b` run above, the opening measured 14.21/s
versus 14.45/s. Across the film 1,210 submissions over 110.742 s measured
10.92/s versus 10.54/s, median call 41.8 versus 45.4 ms, and 95th percentile
interval 152.5 versus 184 ms. The 90–100 s pond interval improved from 5.45
to 7.96/s. The phone remains below the 58 fps target.

## Browser cadence and scene timing

Run `python3 moto_cadence.py` here to replay the timing columns from the full
portrait run at `d06312d5`. The CSV contains only animation timestamps and
UI calls. To extract another capture, run
`python3 moto_cadence.py capture.json --export timing.csv`. The capture's
`data` array holds URL, visibility, capture time, animation timestamps,
export trace and page metadata, in that order. Record the timestamp passed to
a continuously rescheduled `requestAnimationFrame` callback. For each WASM
export, record its name without `zx_web_`, `performance.now()` at entry
rounded to milliseconds, elapsed milliseconds to one decimal place and the
number of WebGL draws issued during the call. Later fields are ignored.

The fastest span of 60 consecutive callback intervals measured 57.744 Hz
across the recording and 15.536 Hz between the first and last scene starts.
The first figure includes the idle cabinet. Neither figure measures display
presentations or establishes a hardware limit. Keep the 58 fps comparison
unrounded. Only 41 of 1,210 scene calls returned within 1000/58 ms.

| Seconds from first submission | Submissions/s | Mean WASM call including WebGL (ms) | Mean return to next start (ms) |
| --- | ---: | ---: | ---: |
| Full run | 10.92 | 42.88 | 48.72 |
| 40–50 | 12.25 | 45.10 | 36.52 |
| 90–100 | 7.96 | 44.66 | 80.96 |

The two time columns partition the interval between adjacent scene starts.
They omit the last call in each window. The pond slowdown occurs primarily
after the call returns. Browser scheduling, other main-thread work and GPU
queueing can all contribute to this gap. Compare it with GPU fence completion
on the phone before attributing it to a shader or the executor. A fence
indicates command completion. Verifying visible frames also requires
presentation timestamps from the compositor.
