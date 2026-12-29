# CSS attribute queries and layout ordering

Run from the repository root. Use the same compiler and harness on both revisions.
Set `tag` to `old` for the baseline and `new` for the optimized build. The baseline
was d2539d5f2 with the test drivers added before editing the production files.

```sh
flags='-O2 -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc'
bench=tests/benchmarks/css
cc $flags "$bench/attributes.c" src/ui/css/*.c -lm -o "$TMPDIR/attr-$tag"
cc $flags "$bench/order.c" src/ui/layout/flex.c -lm -o "$TMPDIR/order-$tag"
python3 "$bench/attributes.py" "$TMPDIR/attr-$tag"
python3 "$bench/compare.py" "$TMPDIR/attr-old" "$TMPDIR/attr-new"
python3 "$bench/compare.py" "$TMPDIR/order-old" "$TMPDIR/order-new"
```

The cssselect2 0.9.0 differential went from 18 failing cases to zero across 1,188
inputs, each checked through both matchers. Ordering checks all positions against
`qsort` with original position as the tie breaker for 528 lists. The timings below
are local CPU medians in milliseconds over five alternating runs. Each query row
uses 10,000 matches against a 2,048-byte value with identical hit counts before
and after. Layout rows include resetting and sorting 1,024 children 100 times.
These isolate selector and ordering costs within CSS and layout.

| Operator | Direct before → after | Compiled before → after |
| --- | --- | --- |
| Prefix miss | 52.947 → 0.989 | 55.482 → 0.279 |
| Case-insensitive suffix hit | 74.720 → 0.904 | 74.483 → 0.364 |
| Dash miss | 54.056 → 0.808 | 52.505 → 0.252 |
| Word hit | 52.360 → 1.917 | 59.356 → 1.340 |
| Substring miss | 45.545 → 1.153 | 45.178 → 0.400 |

| CSS order pattern | Before → after |
| --- | --- |
| 0, sorted with ties | 0.179 → 0.162 |
| 1, reversed | 49.931 → 0.906 |
| 2, repeated keys | 26.633 → 0.865 |
| 3, mixed signed keys | 32.005 → 1.022 |

## Responsive grid workload

`grid_order.c` runs the production ordering, auto-placement and both track sizing
passes. It varies available width, assigns content heights and checks every tile
rectangle against an independent priority-bucket and row-major calculation.
The 50 iterations per sample include verification. This excludes text measurement,
recursive child layout and painting. Keep assertions enabled.

```sh
flags='-O2 -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc -Isrc/ui/layout -Isrc/ui/css'
bench=tests/benchmarks/css
git show 3707fc657^:src/ui/layout/flex.c | cc $flags -x c - -c -o "$TMPDIR/flex-old.o"
git show 3707fc657^:src/ui/css/grid.c | cc $flags "$bench/grid_order.c" "$TMPDIR/flex-old.o" -x c - -lm -o "$TMPDIR/grid-old"
cc $flags "$bench/grid_order.c" src/ui/css/grid.c src/ui/layout/flex.c -lm -o "$TMPDIR/grid-new"
python3 "$bench/compare.py" "$TMPDIR/grid-old" "$TMPDIR/grid-new"
```

Five alternating local CPU medians in milliseconds, before ordering and placement
optimizations versus both enabled. Mixed order uses 17 repeating priorities.

| Columns × rows | Source order | Mixed order |
| --- | --- | --- |
| 5 × 48 | 0.435 → 0.127 (3.4×) | 1.137 → 0.216 (5.3×) |
| 16 × 64 | 1.755 → 0.441 (4.0×) | 14.791 → 0.757 (19.5×) |
| 32 × 64 | 3.427 → 0.802 (4.3×) | 51.595 → 1.464 (35.2×) |

## Native CSS box painting

`paint.c` checks each tiled raster against rendering the same box one scanline at
a time, including untouched stride padding. The 512-pixel tile width follows the
GPU scene painter. `compare.py` also requires identical before/after pixel hashes.
This measures CPU rasterization, excluding GPU upload, compositing the scene and
window presentation. Keep assertions enabled.

```sh
flags='-O2 -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc -Isrc/ui/css'
bench=tests/benchmarks/css
sources="$bench/paint.c src/ui/css/gradient.c src/ui/css/background.c src/ui/css/color.c src/ui/css/numeric.c src/ui/css/syntax.c"
git show 7c231692b:src/ui/css/border.c | cc $flags $sources -x c - -lm -o "$TMPDIR/paint-old"
cc $flags $sources src/ui/css/border.c -lm -o "$TMPDIR/paint-new"
python3 "$bench/compare.py" "$TMPDIR/paint-old" "$TMPDIR/paint-new"
```

Local CPU medians for four renders per sample, five alternating samples per build.

| Box | Pixel hash | Before (ms) | After (ms) | Speedup |
| --- | --- | ---: | ---: | ---: |
| 768 × 240 banner | 7dea9f45 | 27.408 | 0.140 | 195.8× |
| 360 × 180 rounded card | e7f8067d | 10.430 | 0.897 | 11.6× |
| 640 × 96 repeating strip | 8e0e754d | 9.762 | 0.930 | 10.5× |
| Dashed edges | 493d5d7d | 2.446 | 0.603 | 4.1× |
| Inset shadow | d703ba39 | 5.405 | 3.786 | 1.4× |
| No repeat | 50ae220f | 1.375 | 1.409 | 0.98× |
| Spaced repeats | 4b9612c5 | 2.128 | 2.106 | 1.01× |
| Diagonal | 36077529 | 1.940 | 2.023 | 0.96× |

The last three controls do not reuse scanlines. The comparison uses the same
painter for the reference scanlines, so it tests equivalence with the previous
output and tile boundaries, not agreement with an external rendering engine.

## CSS box sizing and transformed scene bounds

The geometry tests use [CSS Sizing](https://www.w3.org/TR/css-sizing-3/#box-sizing)
and [CSS Transforms](https://www.w3.org/TR/css-transforms-1/#transform-rendering)
to calculate expected box corners independently of the renderer. The cases use
both standard and WebKit names. The native harness resolves dimensions and emits
a rectangle into the scene. It checks the shifted rectangle or the bounds of its
paint group. The CPU compositor draws each solid rectangle into a
320×240 frame. Each pixel must match the red interior or black exterior of the
verified bounds, including clipping at the viewport. All 3,072,000 pixels matched.
This covers integer edges and quarter turns, without GPU or antialiasing checks.

```sh
bench=tests/benchmarks/css
cc -O1 -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc "$bench/geometry.c" src/ui/layout/box.c src/ui/layout/scene.c src/ui/layout/transform.c src/ui/css/*.c src/ui/tree.c src/platform/gpu/scene.c src/platform/gpu/raster.c src/platform/gpu/pace.c src/ui/glide.c src/ui/masks.c -lm -o "$TMPDIR/geometry"
python3 "$bench/geometry.py" "$TMPDIR/geometry"
```

The same inputs before and after the fixes gave 27 then zero mismatches in 40
scene bounds. Separately, 18 of the 31 new computed and support-query cases in
`tests/coverage/css/aliases.ts` failed before the fixes and all 31 passed after.

## Legacy flexbox

The [compatibility mappings](https://compat.spec.whatwg.org/#css-property-mappings)
and [2009 keyword tables](https://www.w3.org/TR/2009/WD-css3-flexbox-20090723/)
provide the expected flex fields for `legacy-box-*` and `legacy-display-*` in
`tests/coverage/css/aliases.ts`. The focused probe went from 31 failures to zero
on 34 cases. All 131 earlier alias and eight clamp controls passed. This checks
computed layout inputs and support queries. It does not emulate the 2009 layout
algorithm, implement baseline alignment or verify rendered line breaks.

## Prefixed property lookup

Build `old` against 0663dbb98 and `new` with suffix-length indexing. Each row
performs 400,000 name lookups. The five alternating CPU medians below include
only lookup work. The comparison checks all 16 resulting strings across runs.
Legacy box mappings retain the prefix until their values have been resolved.

```sh
bench=tests/benchmarks/css
cc -O2 -Wall -Wextra -Werror -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc "$bench/names.c" src/ui/css/declarations.c -o "$TMPDIR/names-$tag"
python3 "$bench/compare.py" "$TMPDIR/names-old" "$TMPDIR/names-new"
```

| Names | Before ms | After ms | Ratio |
| --- | ---: | ---: | ---: |
| Legacy box | 25.753 | 2.270 | 11.3× |
| Geometry | 20.980 | 2.495 | 8.4× |
| Motion | 3.504 | 2.548 | 1.4× |
| Standard | 0.413 | 0.426 | 0.97× |

These measurements exclude stylesheet parsing, selector matching and layout.

## Form text and placeholder paint

The `field-*` cases in `tests/coverage/css/aliases.ts` follow
[CSS UI](https://www.w3.org/TR/css-ui-4/), [CSS Text](https://www.w3.org/TR/css-text-3/#overflow-wrap-property)
and [WHATWG Compat](https://compat.spec.whatwg.org/#selectordef--webkit-input-placeholder).
The focused probe had 24 failures in 31 cases on 80ce292e6, zero after the fixes.
All 165 prior alias cases passed. Four additional native checks compare minimum
widths and emitted lines for ten 8px letters in a 32px box. `break-word` keeps
the 80px minimum while `anywhere` reduces it to 8px. Both paint three lines.

```sh
bench=tests/benchmarks/css
cc -O2 -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc "$bench/fields.c" src/ui/layout/text.c src/ui/layout/scene.c src/ui/text_layout.c src/ui/text_input.c src/ui/bidi.c src/ui/select.c src/ui/tree.c src/ui/css/*.c -lm -o "$TMPDIR/fields-$tag"
"$TMPDIR/fields-$tag"
```

Each input computes its own style, selection and placeholder, lays out the hint
and emits a native text paint command. Assertions cover inherited color, selection
background, field width, hint text, size, italic face and placement. The host
supplies fixed ASCII metrics. The timing excludes initial stylesheet registration,
platform font rasterization, live editing and window presentation.

### Pseudo-element cache measurements

Build the same `fields.c` with `computed.c` from f1264129c and the optimized
version, then run `python3 tests/benchmarks/css/compare.py "$TMPDIR/fields-old" "$TMPDIR/fields-new"`.
Five alternating CPU medians in milliseconds follow. Repeat times omit the first
pass. Each pair of timings uses the checksum for the entire run. Physical Alpha
independently recomputed all eight checksums from 44,032 expected widths and
colors. A separate assertion changes the origin color in place and restores it.

| Fields | Passes | Checksum | Total before | Total after | Repeat before | Repeat after |
| ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 16 | 64 | ab9c0400 | 0.649 | 0.415 | 0.502 | 0.276 |
| 128 | 12 | a4140600 | 1.699 | 1.359 | 0.760 | 0.409 |
| 256 | 12 | 48080c00 | 3.362 | 2.689 | 1.483 | 1.047 |
| 384 | 12 | ebdc1200 | 5.093 | 4.016 | 2.345 | 1.499 |
| 512 | 12 | 8f901800 | 6.956 | 5.430 | 3.247 | 2.164 |
| 768 | 12 | d6982400 | 64.379 | 8.057 | 56.345 | 2.843 |
| 1024 | 12 | 1d203000 | 79.592 | 75.898 | 71.950 | 69.841 |
| 1536 | 4 | 55901800 | 41.691 | 38.616 | 30.387 | 29.214 |

At 768 variants the same 2 MiB cache went from zero to 25,344 hits in 27,648
lookups. That yielded 8.0× including the first pass and 19.8× on repeats. Both
larger working sets still evicted every entry before reuse. Smaller sets already
fit and gained 1.3–1.6× overall.

## Positioned rectangular clips

The geometry command above also checks 18 cases against [CSS 2.2 clipping](https://www.w3.org/TR/CSS22/visufx.html#clipping).
The rect offsets resolve from the top and left border edges before transforms.
The harness checks CPU pixels and native box hit tests at every pixel center.
With the 40 earlier geometry controls, 14 of 58 cases failed before the change.
All 58 passed afterward, covering 4,454,400 pixels and as many hit tests.
These are integer-edge fixtures. Rect offsets use the layout engine's signed
16-bit CSS pixel length range and round fractional values to whole pixels.

### Computed style storage

Use the fields command and `compare.py` above with `computed.c` from b2d85023c
and the version that skips zero blocks. Both builds use the same `fields.c`.
Before timing, the harness checks every byte position in isolation, all-zero and
dense styles, changes to a pseudo-element's origin, and the native paint colors
of an input and its placeholder. Five alternating runs gave these CPU medians
in milliseconds. All eight checksums matched the table above.

| Fields | Total before | Total after | Repeat before | Repeat after | Hits before | Hits after |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 16 | 0.658 | 0.739 | 0.446 | 0.530 | 3024 | 3024 |
| 128 | 1.911 | 1.788 | 0.759 | 0.496 | 4224 | 4224 |
| 256 | 4.665 | 3.131 | 2.050 | 1.099 | 8448 | 8448 |
| 384 | 6.098 | 5.261 | 2.217 | 1.586 | 12672 | 12672 |
| 512 | 6.542 | 6.244 | 2.270 | 2.625 | 16896 | 16896 |
| 768 | 9.299 | 9.818 | 3.513 | 3.812 | 25344 | 25344 |
| 1024 | 124.143 | 12.216 | 113.643 | 5.118 | 0 | 33792 |
| 1536 | 55.063 | 14.874 | 40.139 | 2.262 | 0 | 13824 |

Skipping empty 32-byte blocks keeps both larger sets inside the 2 MiB entry
budget. At 1,024 fields this yielded 10.2× overall and 22.2× on repeats. The
four-pass 1,536-field run gained 3.7× overall and 17.7× on repeats. Unpacking
can cost extra time when the original cache already held the working set.

## Transform reference boxes

The geometry command checks 46 additional scenes using [CSS Transforms 1 §6](https://www.w3.org/TR/css-transforms-1/#transform-box).
For CSS layout boxes, `content-box` and `fill-box` use the inner dimensions and
origin. The other three keywords use the border box. Cases cover both sizing
modes, asymmetric padding, scaling, rotated translations and cascade resets.
All 104 scenes passed, including 7,987,200 pixel comparisons and hit tests.
SVG elements without CSS layout boxes are outside these checks.

## Rectangular clip paths

The same private geometry probe checks 69 more scenes against the [CSS Shapes
rectangle definitions](https://www.w3.org/TR/css-shapes-1/#basic-shape-functions).
The initial 60 scenes had 51 failures. Nine more exercise switching between
circle and rectangular clips, including an invalid declaration. The harness
also checks inherited percentages on a differently sized child. The full set
of 173 scenes matched 13,286,400 pixels and as many hit tests. Transformed
empty rectangles have canonical zero bounds in the scene API.

## Explicit clip geometry boxes

Run the same geometry command for 115 more scenes based on [CSS Masking 1
§5.1](https://www.w3.org/TR/css-masking-1/#the-clip-path). The Python fixtures
supply expected coordinates independently of scene bounds. The C probe uses
pixel centers for hits and a signed distance for antialiased circle pixels.
All 288 scenes passed, including 22,118,400 pixels and as many hit tests.
The cases cover seven box names on CSS layout boxes, both shape orders,
negative margins, percentage radii, scaling and fractional rectangle edges.

Rectangles round local edges to whole pixels before transforms. Circle bounds
round outward. These checks cover square box corners and fixed margins, leaving
rounded box clips, resolved auto margins, mixed length-percentage calculations
and SVG elements without CSS layout boxes outside the comparison.

## Rounded clip corners

The geometry probe adds 36 cases for [CSS corner shaping](https://www.w3.org/TR/css-backgrounds-3/#corner-shaping)
and the `round` clause of `inset()`, `rect()` and `xywh()`. For each pixel center,
the reference measures distance to the nearest point on the rectangle joining
four independently specified arc centers. Hits use the radius threshold and
pixels use a one-pixel coverage ramp. The tests include scaling, translation,
inner radii reduced by padding and borders, a positive margin, and a positioned
clip cutting through a rounded box without changing the centers.

Build the geometry command above with the same updated driver on both revisions,
then run `python3 tests/benchmarks/css/geometry.py "$TMPDIR/geometry-before" "$TMPDIR/geometry-after"`.
Five alternating runs of the 288 matching controls took 345.453 and 343.259 ms
median user CPU time, including scene construction, CPU rasterization, hit tests
and reference checks. The 324-scene suite went from 33 failing scenes to zero
across 24,883,200 pixels and as many hit tests.

## Distinct clip corners

The same two-binary command now times the 324 controls and 48 new corner
scenes separately. Build both with the current geometry driver. The reference
uses explicit horizontal and vertical radius pairs in screen pixels, including
[proportional overlap reduction](https://www.w3.org/TR/css-backgrounds-3/#corner-overlap),
percentage resolution, slash syntax, inner edges and transformed boxes. It
checks the quarter ellipse equation at pixel centers and applies its gradient
for antialiasing. The untimed run also checks untransformed row spans.

Five alternating runs gave these median user CPU times, including the reference
checks. The earlier implementation failed all 48 new cases, so their timing
measures the cost of adding the missing curves. The new implementation passed
372 scenes, 28,569,600 pixels and the same number of pointer hit tests.

| Scenes | Before (ms) | After (ms) |
| --- | ---: | ---: |
| 324 controls | 404.286 | 390.317 |
| 48 distinct and elliptical corner cases | 49.028 | 124.522 |

The native scene intersects up to four rounded clips for a distinct-corner
shape, plus its rectangular bounds, within the existing 16-clip limit. These
checks exercise CPU rasterization of the captured scene. They do not cover
hardware shader output or composition of multiple curved shapes on one paint.

## CPU clipping of solid runs

Use the two-binary geometry command above with the current driver on both
revisions. Five alternating runs under private Xvfb gave the following medians
in milliseconds. User CPU includes construction, hits and reference checks.
Raster CPU sums `clock()` intervals around `gpu_raster_draw` alone.

| Scenes | User before | User after | Raster before | Raster after |
| --- | ---: | ---: | ---: | ---: |
| 324 controls | 554.825 | 554.524 | 26.510 | 16.889 |
| 48 distinct and elliptical corners | 159.227 | 104.787 | 46.651 | 14.182 |

The compositor now intersects fully covered spans of upright box clips and
fills their common interior in one run. Edge pixels retain the original
coverage calculation. All 372 scenes passed. A separate untimed check puts an
offset rounded mask on the transform group of each of the 16 scaled corner
scenes. It intersects the independent hit regions and takes the lesser of the
two reference coverages at each pixel. All 16 passed. The separate Mesa
llvmpipe comparison passed the raster suite's tolerance across 1,556 frames.

## Bounding the curved edge on each row

A second pass bounds the antialiasing band with two concentric arcs. It skips
transparent corners and extends solid runs up to the inner arc. Five alternating
runs against the straight-span implementation above used the same private
Xvfb command with `taskset -c 7` before `python3` to keep both binaries on one
logical CPU. Compare medians within this run, since CPU speeds varied between runs.

| Scenes | User before (ms) | User after (ms) | Raster before (ms) | Raster after (ms) |
| --- | ---: | ---: | ---: | ---: |
| 324 controls | 674.147 | 661.605 | 20.403 | 17.183 |
| 48 distinct and elliptical corners | 151.698 | 134.982 | 18.798 | 5.520 |

All 372 scenes and 19 untimed overlapping masks passed, including three extra
ellipse cases with horizontal and vertical radii of 59×3, 4×39 and 58×39 CSS
pixels at double scale. The 1,556-frame Mesa comparison also passed.

## Pointer hit testing

The geometry driver now times `ui_node_box_hit` and storage of one byte per
pixel in a dedicated loop. It then checks each result against the independent
reference. Five alternating runs on private Xvfb with `taskset -c 7` used this
driver for both versions of `src/ui/tree.c` (baseline `3b1ee90d1`). Medians
include the whole 320×240 viewport, so most probes miss the target box.

| Scenes | User before (ms) | User after (ms) | Hits before (ms) | Hits after (ms) |
| --- | ---: | ---: | ---: | ---: |
| 324 controls | 674.068 | 330.014 | 574.655 | 239.793 |
| 48 distinct and elliptical corners | 79.936 | 41.667 | 64.400 | 25.919 |

All 372 scenes and 19 overlapping masks passed. Additional assertions cover
visible overflow, translated ancestors, parent clips and point queries outside
the target box. The timing measures exhaustive box queries, not event latency.
